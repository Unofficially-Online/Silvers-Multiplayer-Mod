/* Anim clock, kept C: the catch-up before a due event (off: animc_catch_up_on has no setter). It stays C:
 * it calls X4's sample and load of a sequence and writes a sequence's start and cache (simulation state), and
 * it never runs, so no run can show a Rust twin equal. The C module includes it at this spot, the Rust
 * module's shell at its end. */

/* The catch-up before due events; off while bays and production modules are held. */
static int animc_catch_up_on;

/* ---- Catch-up before a due event (off: animc_catch_up_on has no setter) ---- */

/* Before a due event is delivered to a docking bay or a production module, every client samples each of its
 * event-driven units at the game time. Each unit is then in its clock state with that state's registrations
 * on every client when the event arrives. Not covered: an event posted for immediate delivery. */
/* An object's primary vtable as a 9.00 RVA, 0 none. Tests replace it. */
static uint32_t animc_class_native(const void *object) {
    uintptr_t vt = 0;
    if (!object || !read_local(object, &vt, 8) || vt < (uintptr_t)image || X4R(vt) >= 0x6fa9000u) {
        return 0;
    }
    return (uint32_t)(X4R(vt));
}
static uint32_t (*animc_class)(const void *object) = animc_class_native;
typedef void *(*animc_sample_fn)(void *sequence, double t);
typedef int (*animc_load_fn)(void *sequence);
static void (*animc_sample_test)(void *sequence, double t); /* tests: in place of X4's sample */
/* Self-loop fast-forward: a unit whose only transition leads back to its own state, taken at once without a
 * draw and with nobody waiting, only repeats that state. The iterations wholly before t are skipped by the
 * same additions the sample makes, and the cached stage is dropped as the stage queue does. The result is the
 * same double on every client; anything unusual is left to X4. */
static void animc_fast_forward(unsigned char *sequence, void *unit, double t) {
    unsigned char *cur = NULL, *next = NULL, *first = NULL, *last = NULL;
    void *wb = NULL, *we = NULL;
    uintptr_t trig[2] = {0, 0};
    int32_t pick[2] = {0, 0};
    if (!read_local((unsigned char *)unit + 0x28, &cur, 8) || !cur ||
        !read_local((unsigned char *)unit + ANIMC_UNIT_NEXT, &next, 8) || next != cur) {
        return;
    }
    if (!read_local((unsigned char *)unit + ANIMC_UNIT_WAIT_BEGIN, &wb, 8) ||
        !read_local((unsigned char *)unit + ANIMC_UNIT_WAIT_END, &we, 8) || wb != we) {
        return;
    }
    if (!read_local(cur + ANIMC_STATE_TRANSITIONS, &first, 8) ||
        !read_local(cur + ANIMC_STATE_TRANSITIONS + 8, &last, 8) || last - first != ANIMC_TRANSITION) {
        return;
    }
    if (!read_local(first + ANIMC_TRANSITION_TRIGGERS, trig, 16) || trig[0] != trig[1] ||
        !read_local(first + 0x40, pick, 8)) {
        return;
    }
    if (!(pick[0] >= 0 && pick[0] <= 2) && pick[1] > 1) {
        return; /* a weighted pick that draws */
    }
    int64_t count = 0, inline_mode = 0;
    double start = 0;
    if (!read_local(sequence + 8, &start, 8) || !read_local(sequence + 0x38, &count, 8) ||
        !read_local(sequence + 0x30, &inline_mode, 8) || count < 1 || count > 64 || !isfinite(start) ||
        !(start <= t)) {
        return;
    }
    unsigned char *const *stages = NULL;
    if (inline_mode == 4) {
        stages = (unsigned char *const *)(sequence + 0x10);
    } else if (!read_local(sequence + 0x10, &stages, 8) || !stages) {
        return;
    }
    float len[64];
    for (int64_t i = 0; i < count; i++) {
        unsigned char *stage = NULL;
        if (!read_local(&stages[i], &stage, 8) || !stage || !read_local(stage + 0xa0, &len[i], 4) ||
            !(len[i] > 0.0f)) {
            return;
        }
    }
    uint64_t n = 0;
    double s = start;
    for (;;) {
        double e = s;
        for (int64_t i = 0; i < count; i++) {
            e = (double)len[i] + e;
        }
        if (!(e <= t) || !(e > s)) {
            break;
        }
        s = e;
        if (++n >= 10000000u) {
            return;
        }
    }
    if (n < 2) {
        return; /* one step: as natively */
    }
    const double cached = -1.0;
    const uint64_t zero = 0;
    memcpy(sequence + 8, &s, 8);
    memcpy(sequence + ANIMC_SEQ_CACHED_TIME, &cached, 8);
    memcpy(sequence + 0x70, &zero, 8);
    InterlockedIncrement64(&animc_forwarded);
    InterlockedExchangeAdd64(&animc_loops_skipped, (LONG64)n);
}
/* One vector of sequences {begin, end} (0x90 bytes each): each event-driven SequenceControlUnit sampled at t.
 * */
static void animc_catch_up_vector(const unsigned char *at, double t) {
    unsigned char *begin = NULL, *end = NULL;
    if (!read_local(at, &begin, 8) || !read_local(at + 8, &end, 8) || !begin || end <= begin ||
        (size_t)(end - begin) % ANIMC_SEQUENCE || (size_t)(end - begin) / ANIMC_SEQUENCE > 256) {
        return;
    }
    for (unsigned char *sequence = begin; sequence < end; sequence += ANIMC_SEQUENCE) {
        void *unit = NULL;
        unsigned char *asset = NULL, loaded = 0;
        if (!read_local(sequence + ANIMC_SEQ_UNIT, &unit, 8) || !unit || animc_class(unit) != ANIMC_UNIT_VT) {
            continue;
        }
        animc_definition_t spare, *d = animc_definition_entry(unit, &spare);
        if (!d || !d->takes) {
            continue;
        }
        if (animc_sample_test) {
            animc_sample_test(sequence, t);
            InterlockedIncrement64(&animc_caught);
            continue;
        }
        if (!read_local(sequence + ANIMC_SEQ_ASSET, &asset, 8) || !asset ||
            !read_local(asset + 0x130, &loaded, 1)) {
            continue;
        }
        if (!loaded) {
            ((animc_load_fn)(void *)(X4P(ANIMC_SEQ_LOAD)))(sequence);
        }
        animc_fast_forward(sequence, unit, t);
        ((animc_sample_fn)(void *)(X4P(ANIMC_SAMPLE)))(sequence, t);
        InterlockedIncrement64(&animc_caught);
    }
}
/* The catch-up of one owner, before its due event. */
static void animc_catch_up(void *source) {
    if (!animc_installed || animc_local_rule != 3 || !source || !stats.issued || animc_context()) {
        return;
    }
    const uint32_t cls = animc_class(source);
    if (cls != ANIMC_DOCK_VT && cls != ANIMC_PRODUCTION_VT) {
        return;
    }
    unsigned char *animations = NULL, *sets = NULL, *sets_end = NULL;
    if (!read_local((unsigned char *)source + ANIMC_SEQUENCES, &animations, 8) || !animations) {
        return;
    }
    double *now = animc_now();
    if (!now) {
        return;
    }
    const double t = *now;
    InterlockedIncrement64(&animc_catchups);
    animc_catch_up_vector(animations, t); /* the component's own sequences (Positional::vfunc622) */
    /* its parts' animation sets that are on: two sequences each, the lights' colour and intensity */
    if (!read_local(animations + ANIMC_SETS, &sets, 8) ||
        !read_local(animations + ANIMC_SETS + 8, &sets_end, 8) || !sets || sets_end <= sets ||
        (size_t)(sets_end - sets) % ANIMC_SET || (size_t)(sets_end - sets) / ANIMC_SET > 256) {
        return;
    }
    for (unsigned char *set = sets; set < sets_end; set += ANIMC_SET) {
        unsigned char on = 0;
        if (!read_local(set + 0x30, &on, 1) || !(on & 1)) {
            continue;
        }
        animc_catch_up_vector(set, t);
        animc_catch_up_vector(set + 0x18, t);
    }
}
