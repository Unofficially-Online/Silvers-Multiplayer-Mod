/* Warp RNG, part: the keyed dispatch; install, check, restore. */

/* ---- The keyed scope ---- */

/* One dispatch; rng is the calling thread's word (NULL when unreadable), tls its thread block. */
static void wr_run(wr_fn original, uint64_t *rng, const unsigned char *tls, void *event, void *listener,
                   void *arg, double time) {
    InterlockedIncrement64(&wr_calls);
    wr_poster_t poster = wr_take_poster(event);
    if (!rng || !InterlockedCompareExchange(&wr_active, 0, 0) || !stats.active || boot_phase != 3 ||
        !stats.issued) {
        ++wr_outside;
        original(event, listener, arg, time);
        return;
    }
    if (GetCurrentThreadId() != ui_thread) {
        ++wr_foreign;
        original(event, listener, arg, time);
        return;
    }
    if (poster.event) {
        ++wr_attributed;
    }
    ++wr_admitted;
    uint64_t runtime = 0, key = 0, space = 0, target = 0;
    unsigned klass = WORLD_KEY_NONE, space_klass;
    unsigned char *record = NULL, head[1] = {0};
    void *direction = NULL;
    if (listener && read_local((unsigned char *)listener + 8, &runtime, 8) && runtime) {
        key = world_identity_key(runtime, &klass);
    }
    if (event && x4_warp_event_read_target_space_at((unsigned char *)event, &target, 8) && target) {
        space = world_identity_key(target, &space_klass);
    }
    if (event && x4_warp_event_read_placement_at((unsigned char *)event, &record, 8) && record) {
        read_local(record, head, 1);
        read_local(record + 0x30, &direction, 8);
    }
    uint32_t ordinal = key ? wr_ordinal(key) : 0;
    if (!key) {
        ++wr_unmapped;
    } else if (!ordinal) {
        ++wr_full;
    }
    int split = wr_mode == WR_SPLIT && key && ordinal;
    uint64_t natural = *rng, seed = natural;
    if (split) {
        seed = lockstep_seed(WR_DOMAIN, stats.issued, key, ordinal, 0, klass);
        *rng = seed;
        ++wr_keyed;
    }
    if (key && klass == WORLD_KEY_SAVED && st_key_watched(key)) {
        wr_watch_note(event, record, key, space, target, ordinal, klass, listener, time);
    }
    __try {
        original(event, listener, arg, time);
    } __finally {
        uint64_t exit = *rng;
        if (split) {
            *rng = natural;
        }
        uint32_t draws = actor_all_steps(seed, exit);
        if (draws == UINT32_MAX) {
            ++wr_unknown;
        } else if (draws) {
            ++wr_drew;
            wr_draws += draws;
        }
        wr_row_t r = {stats.issued,
                      key,
                      space,
                      natural,
                      seed,
                      ordinal,
                      draws,
                      (uint8_t)klass,
                      head[0],
                      (uint8_t)(direction != NULL),
                      (uint8_t)split,
                      0,
                      0,
                      target,
                      poster.tick,
                      poster.site,
                      poster.thread,
                      WR_ROW_WARP,
                      0};
#ifndef WR_OWN_PLATFORM
        memcpy(&r.time, &time, 8);
        if (tls) {
            read_local(tls + 0x300, &r.now, 8);
        }
#else
        memcpy(&r.time, &time, 8);
        WR_TLS_NOW(tls, &r.now);
#endif
        LONG64 index = InterlockedIncrement64(&wr_rows) - 1;
        wr_ring[(uint64_t)index % WR_RING] = r;
        if (AbnormalTermination()) {
            InterlockedIncrement64(&wr_failures);
        }
    }
}
#ifndef WR_OWN_PLATFORM
/* noinline keeps the TEB read out of the caller. */
static __attribute__((noinline)) void wr_dispatch(void *event, void *listener, void *arg, double time) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *tls = slots ? (unsigned char *)slots[0] : NULL;
    wr_run(wr_original_override ? wr_original_override : (wr_fn)(X4P(WR_DISPATCH)),
           tls ? (uint64_t *)(tls + X4_OFF_THREAD_STATE_RNG_STATE) : NULL, tls, event, listener, arg, time);
}

/* ---- Install, check, restore ---- */

static int wr_ctor_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WR_CTOR), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WR_CTOR)), (LONG64)value,
                                                             (LONG64)expected);
    VirtualProtect(X4P(WR_CTOR), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WR_CTOR), 8);
    return actual == expected;
}

/* The constructor's prologue jumps to its thunk (the whole body pinned first). */
static int wr_ctor_install(void) {
    if (!hash_ok(X4P(WR_CTOR), WR_CTOR_SIZE, WR_CTOR_SHA)) {
        return 0;
    }
    intptr_t distance = thunk ? (intptr_t)(thunk + WR_CTOR_THUNK + 32) - (intptr_t)(X4P(WR_CTOR) + 5) : 0;
    if (!thunk || distance < INT32_MIN || distance > INT32_MAX || !thunk_slot_ready(WR_CTOR_THUNK)) {
        return 0;
    }
    memcpy(&wr_ctor_original_word, X4P(WR_CTOR), 8);
    wr_ctor_patched_word = wr_ctor_original_word;
    unsigned char *patch = (unsigned char *)&wr_ctor_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!wr_ctor_swap(wr_ctor_original_word, wr_ctor_patched_word)) {
        return 0;
    }
    wr_ctor_installed = 1;
    return 1;
}

static void wr_ctor_restore(void) {
    if (wr_ctor_installed && wr_ctor_swap(wr_ctor_patched_word, wr_ctor_original_word)) {
        wr_ctor_installed = 0; /* a foreign value stays */
    }
}

/* Before the first admitted frame, on the MoveWorker; needs the world identities. */
static int wr_arm(int mode) {
    if (wr_installed) {
        return stats.active && mode == wr_mode; /* Identical rerun after a loading-UI reload. */
    }
    if ((mode != WR_SPLIT && mode != WR_OBSERVE) || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        wr_stage = "needs";
        return 0;
    }
    if (!wr_pins()) {
        wr_stage = "pins";
        return 0;
    }
    wr_calls = wr_failures = wr_rows = wr_constructed = 0;
    wr_admitted = wr_keyed = wr_unmapped = wr_foreign = wr_outside = wr_full = wr_drew = wr_draws =
            wr_unknown = 0;
    wr_attributed = 0;
    wr_tick = UINT64_MAX;
    memset(wr_slots, 0, sizeof(wr_slots));
    memset(wr_posters, 0, sizeof(wr_posters));
    wr_framed = 0;
    memset(wr_frames, 0, sizeof(wr_frames));
    wr_frame_ok = hash_ok(X4P(WR_FRAME_BLOCK), WR_FRAME_BLOCK_SIZE, WR_FRAME_BLOCK_SHA);
    wr_gtrt_ok = hash_ok(X4P(WR_GTRT), WR_GTRT_SIZE, WR_GTRT_SHA);
    if (!wr_ctor_install()) {
        wr_stage = "ctor";
        return 0;
    }
    wr_mode = mode;
    InterlockedExchange(&wr_active, 1);
    if (!script_rng_slot_swap(WR_ENTRY, X4P(WR_DISPATCH), (void *)wr_dispatch)) {
        InterlockedExchange(&wr_active, 0);
        wr_ctor_restore();
        wr_stage = "entry";
        return 0;
    }
    wr_installed = 1;
    wr_restored = 0;
    wr_stage = "armed";
    return 1;
}

/* Main-thread tick check; any failure stops the gate with reason 143. */
static int wr_check(void) {
    if (InterlockedCompareExchange64(&wr_failures, 0, 0)) {
        wr_stage = "exception";
        return 0;
    }
    const char *why = !wr_owned() ? "entry_changed" : !wr_pins() ? "block_changed" : NULL;
    if (why) {
        wr_stage = why;
        InterlockedIncrement64(&wr_failures);
        return 0;
    }
    return 1;
}

static void wr_restore(void) {
    InterlockedExchange(&wr_active, 0);
    wr_ctor_restore();
    if (!wr_installed) {
        return;
    }
    if (!script_rng_slot_swap(WR_ENTRY, (void *)wr_dispatch, X4P(WR_DISPATCH))) {
        return; /* a foreign value stays */
    }
    wr_installed = 0;
    wr_restored = !wr_ctor_installed;
}
#endif
