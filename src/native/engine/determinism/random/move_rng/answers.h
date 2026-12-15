/* Move RNG, part: observation, the clock's answers, the three wrappers, arming and restore. */

/* ---- Observation ---- */

/* Animations without a noted play (native_gate_body_clock_observe): the first ask in a body's Move about a
 * motion without a note takes one from X4's answers (start = now - elapsed, whole = elapsed + remaining).
 * A later ask whose elapsed X4 has moved forward sets start = now - elapsed again, so a client that first
 * saw a stale value is exact from its next step on. An observed note spent by this clock answers 'over'
 * until a play notes the motion. A joiner gets observed notes with the session's start and refines none. */
static volatile LONG bclk_observe_on;
static volatile LONG64 bclk_observed, bclk_refined;
static double (*bclk_x4_override)(unsigned which, void *self, uint64_t character,
                                  uint64_t motion); /* tests only: 1 remaining, 2 elapsed */
static double bclk_x4(unsigned which, void *self, uint64_t character, uint64_t motion) {
    if (bclk_x4_override) {
        return bclk_x4_override(which, self, character, motion);
    }
    return ((double (*)(void *, uint64_t, uint64_t))(X4P(bclk_targets[which])))(self, character, motion);
}

/* The first simulation ask after boot fixes the session clock. An animation that began
 * within a second of that time (or earlier) was already playing at load. Quantize its
 * duration to 1/4096 second and keep the camera's subsequent elapsed samples out of it. */
#define BCLK_LOAD_SLACK 1.0
#define BCLK_WHOLE_GRAIN 4096.0
static volatile LONG bclk_load_mode;
static double bclk_load_t0;
static int bclk_load_t0_set;
static volatile LONG64 bclk_load_notes, bclk_load_applied, bclk_load_boot;
static uint64_t bclk_load_digest, bclk_load_x4_digest;

static void bclk_load_reset(void) {
    bclk_load_t0 = 0;
    bclk_load_t0_set = 0;
    bclk_load_notes = bclk_load_applied = bclk_load_boot = 0;
    bclk_load_digest = bclk_load_x4_digest = 0;
}

static void bclk_load_first(double now) {
    if (stats.issued && !bclk_load_t0_set && InterlockedCompareExchange(&bclk_load_mode, 0, 0)) {
        bclk_load_t0 = now;
        bclk_load_t0_set = 1;
    }
}

static uint64_t bclk_load_fold(uint64_t digest, uint64_t npc, uint32_t motion, uint64_t value) {
    uint64_t detail = lockstep_mix(((uint64_t)motion << 32) ^ lockstep_mix(value));
    return lockstep_mix(digest ^ lockstep_mix(npc ^ detail));
}

static int bclk_load_rule(uint64_t npc, uint32_t motion, double now, double *start, double *whole) {
    const LONG mode = InterlockedCompareExchange(&bclk_load_mode, 0, 0);
    if (!mode || !stats.issued) {
        return 0;
    }
    bclk_load_first(now);
    if (!(*start <= bclk_load_t0 + BCLK_LOAD_SLACK)) {
        return 0;
    }
    const double w = floor(*whole * BCLK_WHOLE_GRAIN + 0.5) / BCLK_WHOLE_GRAIN;
    if (!(w > 0.0)) {
        return 0;
    }
    uint64_t wb, ms = (uint64_t)(int64_t)llround(*start * 1000.0);
    memcpy(&wb, &w, sizeof(wb));
    InterlockedIncrement64(&bclk_load_notes);
    bclk_load_digest = bclk_load_fold(bclk_load_digest, npc, motion, wb);
    bclk_load_x4_digest = bclk_load_fold(bclk_load_x4_digest, npc, motion, ms);
    if (mode != 2) {
        return 0;
    }
    *start = bclk_load_t0;
    *whole = w;
    InterlockedIncrement64(&bclk_load_applied);
    return 1;
}

static void bclk_observe(void *self, uint64_t character, uint64_t motion) {
    double now = 0;
    if (!InterlockedCompareExchange(&bclk_observe_on, 0, 0) ||
        !InterlockedCompareExchange(&bclk_clock_on, 0, 0) || !bclk_inside || !bclk_npc ||
        GetCurrentThreadId() != ui_thread || !bclk_now(&now)) {
        return;
    }
    bclk_load_first(now);
    bclk_entry_t *e = bclk_find(bclk_npc, bclk_motion_key(motion));
    if (e && !e->observed) {
        return; /* a noted play (running, spent or without a control yet): as before */
    }
    const double elapsed = bclk_x4(2, self, character, motion);
    if (!(elapsed >= 0.0) || !isfinite(elapsed)) {
        return;
    }
    if (e && e->whole > 0.0) {
        if (!(e->over_tick && stats.issued > e->over_tick) &&
            elapsed > e->seen) { /* running, X4 stepped it forward: exact */
            e->start = now - elapsed;
            e->seen = elapsed;
            InterlockedIncrement64(&bclk_refined);
        }
        return; /* spent: over until a play notes it */
    }
    const double remaining = bclk_x4(1, self, character, motion);
    if (!(remaining > 0.0) || !isfinite(remaining)) {
        return;
    }
    if (!stats.issued && InterlockedCompareExchange(&bclk_load_mode, 0, 0) == 2) {
        InterlockedIncrement64(&bclk_load_boot);
        return;
    }
    double start = now - elapsed, whole = elapsed + remaining, seen = elapsed;
    if (bclk_load_rule(bclk_npc, bclk_motion_key(motion), now, &start, &whole)) {
        seen = INFINITY;
    }
    if (!e) {
        e = bclk_entry(bclk_npc, bclk_motion_key(motion), 1);
    }
    e->start = start;
    e->whole = whole;
    e->seen = seen;
    e->observed = 1;
    e->over_tick = 0;
    InterlockedIncrement64(&bclk_observed);
}

/* ---- The clock's answers ---- */

/* The simulation's answer for the NPC whose Move runs: 1 with *elapsed and *whole, 0 = X4's own answers. */
static int bclk_clock(uint64_t motion, double *elapsed, double *whole) {
    double now = 0;
    if (!InterlockedCompareExchange(&bclk_clock_on, 0, 0) || !bclk_inside || !bclk_npc ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    bclk_entry_t *e = bclk_find(bclk_npc, bclk_motion_key(motion));
    if (e && e->observed && e->whole > 0.0 && e->over_tick &&
        stats.issued > e->over_tick) { /* an observed note spent: over */
        *elapsed = *whole = e->whole;
        InterlockedIncrement64(&bclk_answers);
        return 1;
    }
    if (!e || !(e->whole > 0.0) || (e->over_tick && stats.issued > e->over_tick) || !bclk_now(&now)) {
        return 0;
    }
    *elapsed = now > e->start ? now - e->start : 0.0;
    *whole = e->whole;
    if (*elapsed >= *whole && !e->over_tick) {
        e->over_tick = stats.issued ? stats.issued : 1;
    }
    InterlockedIncrement64(&bclk_answers);
    return 1;
}

static void bclk_note_for(uint64_t npc, unsigned which, uint64_t motion, uint64_t value) {
    if (!bclk_ring || !npc || !InterlockedCompareExchange(&bclk_on, 0, 0)) {
        return;
    }
    const LONG64 index = InterlockedIncrement64(&bclk_cursor) - 1;
    bclk_ring[(uint64_t)index % BCLK_ROWS] = (bclk_row_t){stats.issued, npc, value, (uint32_t)motion, which};
}

static void bclk_note(unsigned which, uint64_t motion, uint64_t value) {
    if (bclk_inside) {
        bclk_note_for(bclk_npc, which, motion, value);
    }
}

/* An ask inside a body's Move: the character is that body's (bclk_char_note). */
static void bclk_asked(uint64_t character) {
    if (bclk_inside && bclk_npc && GetCurrentThreadId() == ui_thread &&
        InterlockedCompareExchange(&bclk_clock_on, 0, 0)) {
        bclk_char_note(character, bclk_npc);
    }
}

/* ---- The three wrappers ---- */

static unsigned char bclk_active(void *self, uint64_t character, uint64_t motion, unsigned char queued) {
    unsigned char r = ((unsigned char (*)(void *, uint64_t, uint64_t, unsigned char))(X4P(bclk_targets[0])))(
            self, character, motion, queued);
    double elapsed = 0, whole = 0;
    bclk_asked(character);
    bclk_adopt(character, motion);
    bclk_observe(self, character, motion);
    if (bclk_clock(motion, &elapsed, &whole)) {
        r = elapsed < whole;
    }
    bclk_note(0, motion, r);
    return r;
}

static double bclk_remaining(void *self, uint64_t character, uint64_t motion) {
    double r = ((double (*)(void *, uint64_t, uint64_t))(X4P(bclk_targets[1])))(self, character, motion);
    double elapsed = 0, whole = 0;
    bclk_asked(character);
    bclk_adopt(character, motion);
    bclk_observe(self, character, motion);
    if (bclk_clock(motion, &elapsed, &whole)) {
        r = whole > elapsed ? whole - elapsed : 0.0;
    }
    uint64_t bits;
    memcpy(&bits, &r, 8);
    bclk_note(1, motion, bits);
    return r;
}

static double bclk_elapsed(void *self, uint64_t character, uint64_t motion) {
    double r = ((double (*)(void *, uint64_t, uint64_t))(X4P(bclk_targets[2])))(self, character, motion);
    double elapsed = 0, whole = 0;
    bclk_asked(character);
    bclk_adopt(character, motion);
    bclk_observe(self, character, motion);
    if (bclk_clock(motion, &elapsed, &whole)) {
        r = elapsed;
    }
    uint64_t bits;
    memcpy(&bits, &r, 8);
    bclk_note(2, motion, bits);
    return r;
}

static void *bclk_wrapper(unsigned i) {
    return i == 0 ? (void *)bclk_active : i == 1 ? (void *)bclk_remaining : (void *)bclk_elapsed;
}

/* ---- Arm and restore ---- */

/* The three entries (before the first tick; the move RNG module armed). rows: the diagnostic ring; clock: the
 * simulation's answers. Either may be asked first; the entries are swapped once. */
static int bclk_arm(int rows, int clock) {
    if (!mrng_installed) {
        return 0;
    }
    if (!bclk_installed) {
        if (stats.issued) {
            return 0;
        }
        for (unsigned i = 0; i < 3; i++) {
            if (*(void *volatile *)(X4P(BCLK_VTABLE) + (26u + i) * 8u) != (void *)(X4P(bclk_targets[i]))) {
                return 0;
            }
        }
        for (unsigned i = 0; i < 3; i++) {
            if (!hash_ok(X4P(bclk_targets[i]), 0x20, bclk_shas[i])) {
                return 0;
            }
        }
        for (unsigned i = 0; i < 3; i++) {
            if (!script_rng_slot_swap(BCLK_VTABLE + (26u + i) * 8u, X4P(bclk_targets[i]), bclk_wrapper(i))) {
                return 0;
            }
        }
        bclk_installed = 1;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        memset(bclk_chars, 0, sizeof(bclk_chars));
        bclk_plays = bclk_noted = bclk_answers = bclk_outside = bclk_ambiguous = bclk_observed =
                bclk_refined = bclk_runtime_plays = bclk_rekeyed = 0;
        memset(bclk_pending, 0, sizeof(bclk_pending));
        bclk_pending_taken = bclk_pending_expired = 0;
        bclk_load_reset();
    }
    if (rows) {
        if (!bclk_ring) {
            bclk_ring = VirtualAlloc(NULL, sizeof(bclk_row_t) * BCLK_ROWS, MEM_COMMIT | MEM_RESERVE,
                                     PAGE_READWRITE);
            SESSION_BUFFER(bclk_ring);
        }
        if (!bclk_ring) {
            return 0;
        }
        InterlockedExchange(&bclk_on, 1);
    }
    if (clock) {
        InterlockedExchange(&bclk_clock_on, 1);
    }
    return 1;
}

static int bclk_load_arm(int mode) {
    if ((mode != 1 && mode != 2) || !bclk_installed || !InterlockedCompareExchange(&bclk_clock_on, 0, 0) ||
        !InterlockedCompareExchange(&bclk_observe_on, 0, 0)) {
        return 0;
    }
    if (InterlockedCompareExchange(&bclk_load_mode, 0, 0) == mode) {
        return 1;
    }
    if (stats.issued) {
        return 0;
    }
    bclk_load_reset();
    InterlockedExchange(&bclk_load_mode, mode);
    return 1;
}

static void bclk_restore(void) {
    InterlockedExchange(&bclk_on, 0);
    InterlockedExchange(&bclk_clock_on, 0);
    InterlockedExchange(&bclk_observe_on, 0);
    InterlockedExchange(&bclk_load_mode, 0);
    if (!bclk_installed) {
        return;
    }
    for (unsigned i = 0; i < 3; i++) {
        (void)script_rng_slot_swap(BCLK_VTABLE + (26u + i) * 8u, bclk_wrapper(i), X4P(bclk_targets[i]));
    }
    bclk_installed = 0;
}
