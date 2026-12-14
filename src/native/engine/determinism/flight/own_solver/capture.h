/* Own solver, part: the wrapped call (MoveWorker, slot 3). */

/* ---- The wrapped call (MoveWorker, slot 3) ---- */

static unsigned char *osolv_controller(void) {
    const unsigned k = stats.slot;
    return k == 1                                           ? pnat_controller
           : k >= 2 && k <= PILOT_SLOTS && pslots[k].seated ? pslots[k].controller
                                                            : NULL;
}
static const osolv_state *osolv_post(uint64_t tick) {
    const osolv_note *n = &osolv_notes[tick % OSOLV_RING];
    return tick && n->tick == tick && n->valid ? &osolv_posts[tick % OSOLV_RING] : NULL;
}
static const osolv_delta *osolv_between(uint64_t tick) {
    const osolv_delta *d = &osolv_deltas[tick % OSOLV_RING];
    return tick && d->tick == tick && d->valid && !d->overflow ? d : NULL;
}
static void osolv_before(uint64_t tick, unsigned char *block, const void *acceleration, const void *local,
                         const void *pose, const void *velocity) {
    osolv_delta *d = &osolv_deltas[tick % OSOLV_RING];
    d->tick = tick;
    d->valid = 0;
    d->count = 0;
    const osolv_note *last = &osolv_notes[(tick - 1) % OSOLV_RING];
    const osolv_state *before = osolv_post(tick - 1);
    if (!before || last->block != block) {
        return;
    }
    osolv_take(osolv_pre, block, acceleration, local, pose, velocity);
    osolv_diff(d, before, osolv_pre);
    d->valid = 1;
    if (d->overflow) {
        ++osolv_overflows;
    }
    if (d->foreign) {
        ++osolv_foreigns;
    }
}
static void osolv_after(uint64_t tick, unsigned char *block, const void *acceleration, const void *local,
                        const void *pose, const void *velocity) {
    osolv_note *n = &osolv_notes[tick % OSOLV_RING];
    osolv_state *post = &osolv_posts[tick % OSOLV_RING];
    n->tick = tick;
    n->valid = 0;
    n->block = block;
    osolv_take(post, block, acceleration, local, pose, velocity);
    n->valid = 1;
    if (!osolv_checks) {
        return;
    }
    const osolv_state *before = osolv_post(tick - 1);
    const osolv_delta *d = osolv_between(tick);
    if (!before || !d) {
        ++osolv_one_skipped;
        return;
    }
    /* one: from the step before with all X4 put in, its pose and velocity too */
    memcpy(osolv_work, before, sizeof(*osolv_work));
    osolv_apply(osolv_work, d, 7u);
    memcpy(osolv_work->pose, d->pose, sizeof(d->pose));
    memcpy(osolv_work->velocity, d->velocity, sizeof(d->velocity));
    if (!osolv_step()) {
        return;
    }
    unsigned words = 0;
    if (memcmp(osolv_work->words, post->words, OSOLV_BYTES)) {
        for (unsigned i = 0; i < OSOLV_WORDS; i++) {
            words += osolv_work->words[i] != post->words[i];
        }
    }
    ++osolv_one;
    osolv_one_words += words;
    if (!words && osolv_bits_equal(osolv_work->pose, post->pose) &&
        !memcmp(osolv_work->velocity, post->velocity, sizeof(post->velocity))) {
        ++osolv_one_exact;
    }
}
static uint64_t osolv_hook(void *block, void *acceleration, void *local, void *pose, void *velocity) {
    const osolv_fn original = osolv_test_fn ? osolv_test_fn : (osolv_fn)(void *)(X4P(OSOLV_TARGET));
    unsigned char *c;
    const uint64_t tick = stats.issued;
    int own = 0;
    ++osolv_calls;
    if (osolv_armed && !osolv_failed && stats.active && tick && GetCurrentThreadId() == ui_thread &&
        !join_catching_up() && (c = osolv_controller()) != NULL && (unsigned char *)block == c + OSOLV_AT) {
        if (osolv_notes[tick % OSOLV_RING].tick == tick) {
            ++osolv_again;
            osolv_notes[tick % OSOLV_RING].valid = 0;
        } /* twice in a step: not a step */
        else {
            own = 1;
        }
    }
    double us = 0;
    if (own) {
        const double t = osolv_now_us();
        osolv_before(tick, block, acceleration, local, pose, velocity);
        us = osolv_now_us() - t;
    }
    const uint64_t result = original(block, acceleration, local, pose, velocity);
    if (own) {
        const double t = osolv_now_us();
        osolv_after(tick, block, acceleration, local, pose, velocity);
        osolv_us[0] = us + osolv_now_us() - t;
        ++osolv_own;
    }
    return result;
}
