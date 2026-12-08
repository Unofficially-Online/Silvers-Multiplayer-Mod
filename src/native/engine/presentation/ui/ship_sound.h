/* Ship sound RNG: a ship's sound start draws its random numbers from a private word, not the simulation's.
 * X4's start of a ship's sounds draws from the thread's word, and two of its callers decide per client (the
 * cockpit's local input and the camera entering a ship), so the extra draws moved the simulation's numbers.
 * The seven ship classes' vtable slot points at a wrapper that runs X4's start on a private word.
 * Turn on: native_gate_ship_sound_rng = 'split' (on in every session); 'observe' only counts. Stop 140.
 * History: docs/native/history/ship_sound.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/ui/lua/ship_sound_lua.h).
 *   ss_arm(mode)                gate.ship_sound_rng: before the first admitted frame (main thread)
 *   ss_wrapper(...)             called by X4: ship vtable slot 1143 of the seven ship classes, any thread
 *   ss_check()                  every gate tick: an exception, a lost slot or a changed body stop it
 *   ss_owned()                  the gate's list of owned sites (fingerprints, the stop's check)
 *   ss_restore()                at the stop: the slots back by compare-and-swap; a foreign value stays
 *   ss_status(out, capacity)    gate.ship_sound_rng_status: the SHIP_SOUND_RNG row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ship_sound_rng   'split' (default) | 'observe': counts; X4 keeps the caller's word */

/* ---- X4 code this module needs, and our seed domain ---- */

#define SS_TARGET 0x7c8bc0u
#define SS_BODY 0x98u
#define SS_BODY_SHA "2cba1e39c86ca249094efd80bbad0003454208e3f71ad9d95fbbe36061fd1ff3"
#define SS_SLOT 0x23b8u
#define SS_VTABLES 7u
#define SS_STOP_REASON 140u /* 132 is the weapon fire module's */
#define SS_DOMAIN 0x58344c5353444e44ULL /* "X4LSSDND" */
enum {
    SS_OFF,
    SS_SPLIT,
    SS_OBSERVE
};
static const unsigned ss_vtables[SS_VTABLES] = {0x2b84a98u, 0x2b7d738u, 0x2b7feb8u, 0x2b82440u,
                                                0x2b9bff8u, 0x2b99a88u, 0x2b789b0u};
typedef uintptr_t (*ss_fn)(void *, void *, void *, uintptr_t);

/* ---- State ---- */

/* Mode and slots: the main thread (arm, check, restore). ss_active is read by the wrapper on any thread. */
static int ss_mode, ss_installed, ss_restored;
static unsigned char ss_swapped[SS_VTABLES];
static volatile LONG ss_active;
/* The wrapper's counters, any thread (interlocked); the frame_ counts are the main thread's, per admitted
 * step. */
static volatile LONG64 ss_calls, ss_drew, ss_draws, ss_unknown, ss_foreign, ss_counter, ss_failures;
static uint64_t ss_tick = UINT64_MAX, ss_frame_calls, ss_frame_drew, ss_frame_draws;
static ss_fn ss_original_override; /* tests only; NULL runs X4's start */
static const char *ss_stage = "idle";

/* ---- The seven vtable slots ---- */

/* 1 when X4's start is the pinned body and every slot holds it (or our wrapper, once installed). */
static int ss_pins(void) {
    if (!hash_ok(X4P(SS_TARGET), SS_BODY, SS_BODY_SHA)) {
        return 0;
    }
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        void *slot = NULL;
        if (!read_local(X4P(ss_vtables[i]) + SS_SLOT, &slot, 8)) {
            return 0;
        }
        if (slot != (void *)(X4P(SS_TARGET)) && !(ss_installed && ss_swapped[i])) {
            return 0;
        }
    }
    return 1;
}

/* ---- The wrapper ---- */

/* One sound start: the original with a private word ('split') or the caller's ('observe'). */
static uintptr_t ss_run(ss_fn original, uint64_t *rng, void *self, void *list, void *data, uintptr_t flag) {
    InterlockedIncrement64(&ss_calls);
    if (!rng || !InterlockedCompareExchange(&ss_active, 0, 0)) {
        return original(self, list, data, flag);
    }
    int main = GetCurrentThreadId() == ui_thread, split = ss_mode == SS_SPLIT;
    if (!main) {
        InterlockedIncrement64(&ss_foreign);
    }
    uint64_t saved = *rng, seed = saved;
    uintptr_t result = 0;
    if (split) {
        seed = lockstep_seed(SS_DOMAIN, (uint64_t)InterlockedIncrement64(&ss_counter), 0, 0, 0, 0);
        *rng = seed;
    }
    __try {
        result = original(self, list, data, flag);
    } __finally {
        uint64_t exit = *rng;
        if (split) {
            *rng = saved;
        }
        uint32_t draws = actor_all_steps(seed, exit);
        if (draws == UINT32_MAX) {
            InterlockedIncrement64(&ss_unknown);
        } else if (draws) {
            InterlockedIncrement64(&ss_drew);
            InterlockedAdd64(&ss_draws, draws);
        }
        if (main) {
            if (ss_tick != stats.issued) {
                ss_tick = stats.issued;
                ss_frame_calls = ss_frame_drew = ss_frame_draws = 0;
            }
            ++ss_frame_calls;
            if (draws && draws != UINT32_MAX) {
                ++ss_frame_drew;
                ss_frame_draws += draws;
            }
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64(&ss_failures);
        }
    }
    return result;
}
static __attribute__((noinline)) uintptr_t ss_wrapper(void *self, void *list, void *data, uintptr_t flag) {
    return ss_run(ss_original_override ? ss_original_override : (ss_fn)(X4P(SS_TARGET)), actor_all_tls_rng(),
                  self, list, data, flag);
}

/* ---- Ownership of the slots ---- */

static int ss_owned(void) {
    if (!ss_installed) {
        return 1;
    }
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        if (ss_swapped[i] && *(void *volatile *)(X4P(ss_vtables[i]) + SS_SLOT) != (void *)ss_wrapper) {
            return 0;
        }
    }
    return 1;
}
/* Give every slot we hold back; returns 1 when none is left. */
static int ss_unswap(void) {
    int all = 1;
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        if (ss_swapped[i]) {
            if (script_rng_slot_swap(ss_vtables[i] + SS_SLOT, (void *)ss_wrapper, X4P(SS_TARGET))) {
                ss_swapped[i] = 0;
            } else {
                all = 0;
            }
        }
    }
    return all;
}

/* ---- Arming, tick check, stop ---- */

/* Before the first admitted frame, on the MoveWorker. */
static int ss_arm(int mode) {
    if (ss_installed) {
        return stats.active && mode == ss_mode;
    }
    if ((mode != SS_SPLIT && mode != SS_OBSERVE) || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!ss_pins()) {
        ss_stage = "pins";
        return 0;
    }
    ss_calls = ss_drew = ss_draws = ss_unknown = ss_foreign = ss_counter = ss_failures = 0;
    ss_tick = UINT64_MAX;
    ss_frame_calls = ss_frame_drew = ss_frame_draws = 0;
    ss_mode = mode;
    InterlockedExchange(&ss_active, 1);
    ss_installed = 1;
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        if (!script_rng_slot_swap(ss_vtables[i] + SS_SLOT, X4P(SS_TARGET), (void *)ss_wrapper)) {
            InterlockedExchange(&ss_active, 0);
            ss_unswap();
            ss_installed = 0;
            ss_stage = "slot";
            return 0;
        }
        ss_swapped[i] = 1;
    }
    ss_restored = 0;
    ss_stage = "armed";
    return 1;
}
/* Main-thread tick check; any failure stops the gate with SS_STOP_REASON. */
static int ss_check(void) {
    if (InterlockedCompareExchange64(&ss_failures, 0, 0)) {
        ss_stage = "exception";
        return 0;
    }
    const char *why = !ss_owned() ? "slot_changed" : !ss_pins() ? "block_changed" : NULL;
    if (why) {
        ss_stage = why;
        InterlockedIncrement64(&ss_failures);
        return 0;
    }
    return 1;
}
static void ss_restore(void) {
    InterlockedExchange(&ss_active, 0);
    if (!ss_installed) {
        return;
    }
    if (!ss_unswap()) {
        return; /* a foreign value stays */
    }
    ss_installed = 0;
    ss_restored = 1;
}

/* ---- Status ---- */

static int ss_status(char *out, size_t capacity) {
    int fresh = ss_tick == stats.issued;
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", ss_mode == SS_SPLIT ? "split" : ss_mode == SS_OBSERVE ? "observe" : "off");
    status_int(&row, "installed", ss_installed);
    status_u64(&row, "frame", ss_tick == UINT64_MAX ? 0 : ss_tick);
    status_u64(&row, "calls", fresh ? ss_frame_calls : 0);
    status_u64(&row, "drew", fresh ? ss_frame_drew : 0);
    status_u64(&row, "draws", fresh ? ss_frame_draws : 0);
    status_i64(&row, "total_calls", ss_calls);
    status_i64(&row, "total_drew", ss_drew);
    status_i64(&row, "total_draws", ss_draws);
    status_i64(&row, "unknown", ss_unknown);
    status_i64(&row, "foreign", ss_foreign);
    status_int(&row, "restored", ss_restored);
    status_text(&row, "stage", ss_stage);
    status_i64(&row, "failures", ss_failures);
    return status_end(&row);
}
