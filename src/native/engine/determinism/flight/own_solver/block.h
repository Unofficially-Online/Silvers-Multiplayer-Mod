/* Own solver, part: block words, X4's clock and one private step. */

/* ---- Block words ---- */

static double osolv_now_us(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return 1e6 * (double)t.QuadPart / (double)f.QuadPart;
}
static unsigned osolv_class(unsigned index) {
    if (index == 1u || index == 2u || index == 3u || index == 8u) {
        return OSOLV_CLOCK; /* +0x08 left over, +0x10 dt, +0x18 substeps, +0x40 time */
    }
    for (unsigned s = 0; s < 2; s++) {
        const unsigned at = ((s ? OSOLV_ANGULAR : OSOLV_LINEAR) + OSOLV_WANT) / 8u,
                       flag = ((s ? OSOLV_ANGULAR : OSOLV_LINEAR) + OSOLV_WANT_FLAG) / 8u;
        if ((index >= at && index < at + 6u) || index == flag) {
            return OSOLV_WANTED;
        }
    }
    return OSOLV_OTHER;
}
/* Copy count words, every one that points into [from, from + the block) moved by delta. */
static void osolv_copy(uint64_t *to, const uint64_t *source, unsigned count, uint64_t from, uint64_t delta) {
    for (unsigned i = 0; i < count; i++) {
        const uint64_t q = source[i];
        to[i] = q + ((q - from < OSOLV_BYTES) ? delta : 0);
    }
}
static void osolv_take(osolv_state *to, const void *block, const void *acceleration, const void *local,
                       const void *pose, const void *velocity) {
    osolv_copy(to->words, (const uint64_t *)block, OSOLV_WORDS, (uint64_t)(uintptr_t)block,
               (uint64_t)(uintptr_t)osolv_work->words - (uint64_t)(uintptr_t)block);
    memcpy(to->acceleration, acceleration, 32);
    memcpy(to->local, local, 32);
    memcpy(to->pose, pose, 64);
    memcpy(to->velocity, velocity, 32);
}
static uint64_t *osolv_word(osolv_state *s, unsigned index) {
    return s->words + index;
} /* the acceleration follows the block */
static double osolv_lanes(const float *a, const float *b) {
    double n = 0;
    for (unsigned i = 0; i < 3; i++) {
        const double d = (double)a[i] - (double)b[i];
        n += d * d;
    }
    return sqrt(n);
}
/* pre against the state after the step before: the words X4 put in, and what it
 * did to the pose and the velocity. */
static void osolv_diff(osolv_delta *d, const osolv_state *before, const osolv_state *pre) {
    d->count = d->overflow = d->foreign = 0;
    d->foreign_p = d->foreign_v = d->foreign_w = 0;
    for (unsigned at = 0; at < OSOLV_ALL; at += OSOLV_CHUNK) {
        const unsigned n = OSOLV_ALL - at < OSOLV_CHUNK ? OSOLV_ALL - at : OSOLV_CHUNK;
        if (!memcmp(before->words + at, pre->words + at, n * 8u)) {
            continue;
        }
        for (unsigned i = at; i < at + n; i++) {
            if (before->words[i] == pre->words[i]) {
                continue;
            }
            if (d->count >= OSOLV_DELTAS) {
                ++d->overflow;
                continue;
            }
            d->index[d->count] = (uint16_t)i;
            d->value[d->count++] = pre->words[i];
        }
    }
    memcpy(d->pose, pre->pose, sizeof(d->pose));
    memcpy(d->velocity, pre->velocity, sizeof(d->velocity));
    if (memcmp(before->pose, pre->pose, sizeof(d->pose))) {
        d->foreign |= 1u;
        d->foreign_p = osolv_lanes(before->pose, pre->pose);
    }
    if (memcmp(before->velocity, pre->velocity, sizeof(d->velocity))) {
        d->foreign |= 2u;
        d->foreign_v = osolv_lanes(before->velocity, pre->velocity);
        d->foreign_w = osolv_lanes(before->velocity + 4, pre->velocity + 4);
    }
}
static void osolv_apply(osolv_state *s, const osolv_delta *d, unsigned classes) { /* a bit per class */
    for (unsigned i = 0; i < d->count; i++) {
        if (classes >> osolv_class(d->index[i]) & 1u) {
            *osolv_word(s, d->index[i]) = d->value[i];
        }
    }
}

/* ---- X4's clock and one private step ---- */

/* X4's clock of the block (0xd94700): the time left over and this step's, in whole
 * substeps. 0: not one X4 leaves. */
static int osolv_clock(osolv_state *s) {
    double step, left, dt, time;
    memcpy(&step, s->words, 8);
    memcpy(&left, s->words + 1, 8);
    memcpy(&dt, s->words + 2, 8);
    memcpy(&time, s->words + 8, 8);
    if (!(step > 1e-4 && step < 1.0) || !(dt > 1e-4 && dt < 1.0) || !(left >= -1.0 && left <= 1.0) ||
        !isfinite(time)) {
        return 0;
    }
    const double x = dt + left, n = floor(x / step);
    const int32_t substeps = (int32_t)n;
    left = x - n * step;
    time += dt;
    memcpy(s->words + 1, &left, 8);
    memcpy((unsigned char *)s->words + 0x18, &substeps, 4);
    memcpy(s->words + 8, &time, 8);
    return 1;
}
/* One private step of osolv_work. 0 after an exception or a block X4 would not leave (its loop runs on the clock). */
static int osolv_step(void) {
    osolv_state *w = osolv_work;
    double step, time, done;
    memcpy(&step, w->words, 8);
    memcpy(&time, w->words + 8, 8);
    memcpy(&done, (unsigned char *)w->words + 0x218, 8);
    if (osolv_failed || !(step > 1e-4) || !isfinite(time) || !isfinite(done) || time - done > 2.0) {
        ++osolv_bad;
        return 0;
    }
    __try {
        (osolv_test_fn ? osolv_test_fn : (osolv_fn)(void *)(X4P(OSOLV_TARGET)))(
                w->words, w->acceleration, w->local, w->pose, w->velocity);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        osolv_failed = 1;
        osolv_stage = "fault";
        return 0;
    }
    return 1;
}
static int osolv_wish(unsigned axis, double value) { /* 0..2 linear x y z, 3..5 pitch yaw roll */
    float epsilon = 0;
    if (!osolv_test_request &&
        !read_local(X4P(axis < 3 ? OSOLV_EPS_LINEAR : OSOLV_EPS_ANGULAR), &epsilon, 4)) {
        return 0;
    }
    if (!isfinite(value) || !isfinite(epsilon) || osolv_failed) {
        return 0;
    }
    unsigned char *sub = (unsigned char *)osolv_work->words + (axis < 3 ? OSOLV_LINEAR : OSOLV_ANGULAR);
    __try {
        (osolv_test_request ? osolv_test_request : (osolv_request_fn)(void *)(X4P(OSOLV_REQUEST)))(
                sub, value, (int)(axis % 3u), (double)epsilon);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        osolv_failed = 1;
        osolv_stage = "fault";
        return 0;
    }
    return 1;
}
/* The wanted velocity of an axis as X4 last asked for it (the plain one over its gain). */
static double osolv_wanted(const osolv_state *s, unsigned axis) {
    const unsigned char *sub = (const unsigned char *)s->words + (axis < 3 ? OSOLV_LINEAR : OSOLV_ANGULAR);
    double v, g;
    memcpy(&v, sub + OSOLV_WANT_PLAIN + 8u * (axis % 3u), 8);
    memcpy(&g, sub + OSOLV_WANT_GAIN + 8u * (axis % 3u), 8);
    return fabs(g) > 1e-9 ? v / g : v;
}
static int osolv_bits_equal(const float *a, const float *b) {
    return !memcmp(a, b, 16 * sizeof(float));
}
