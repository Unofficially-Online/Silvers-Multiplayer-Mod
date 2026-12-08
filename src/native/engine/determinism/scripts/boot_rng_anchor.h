/* Boot RNG anchor (experiment, excluded from every session): sets the UI thread's RNG word once during load.
 * The word already differed between clients when the first saved AI script ran, so every later draw differed.
 * This writes a given seed into that word at the first AI script run, event or action of boot phase 2.
 * Turn on: native_gate_boot_rng_anchor = the seed (16 hex digits);
 * native_gate_boot_rng_anchor_mask = 1 script run | 2 event | 4 action (default 7).
 * Limits: one write, no restore, other threads untouched; the script RNG's boot scope refuses it.
 * History: docs/native/history/boot_rng_anchor.md */

/* Entry points.
 * The gate.* methods are in determinism/scripts/lua/boot_rng_anchor_lua.h.
 *   boot_rng_anchor_arm(seed, mask)        gate.boot_rng_anchor: before the load, UI thread
 *   boot_rng_anchor_apply(kind)            interrupt.h (run, event), npc/nested_action.h (action): every AI
 *                                          script entry; writes once, in boot phase 2
 *   boot_rng_anchor_status(out, capacity)  gate.boot_rng_anchor_status: the BOOT_RNG_ANCHOR status row
 *   boot_rng_anchor_armed                  read by md/script_rng_hooks.h, which refuses its boot scope then */

/* ---- State ---- */

enum {
    BOOT_ANCHOR_RUN = 1,
    BOOT_ANCHOR_EVENT = 2,
    BOOT_ANCHOR_ACTION = 3
};
static volatile LONG boot_rng_anchor_armed;
static int boot_rng_anchor_applied;
static unsigned boot_rng_anchor_kind, boot_rng_anchor_mask = 7;
static DWORD boot_rng_anchor_thread;
static uint64_t boot_rng_anchor_seed, boot_rng_anchor_before, boot_rng_anchor_elapsed;
static volatile LONG64 boot_rng_anchor_failures, boot_rng_anchor_late;

/* ---- The one write ---- */

static void boot_rng_anchor_apply(unsigned kind) {
    if (!boot_rng_anchor_armed || boot_rng_anchor_applied || !(boot_rng_anchor_mask & (1u << (kind - 1)))) {
        return;
    }
    if (!stats.active || !boot_mode || GetCurrentThreadId() != ui_thread) {
        return;
    }
    if (boot_phase != 2 || stats.issued) {
        /* An entry after the load without an anchor: the anchor point was missed. */
        if (boot_phase == 3) {
            InterlockedIncrement64(&boot_rng_anchor_late);
        }
        return;
    }
    uint64_t *rng = interrupt_rng();
    if (!rng) {
        InterlockedIncrement64(&boot_rng_anchor_failures);
        return;
    }
    ULONGLONG now = GetTickCount64();
    boot_rng_anchor_before = *rng;
    *rng = boot_rng_anchor_seed;
    if (*rng != boot_rng_anchor_seed) {
        InterlockedIncrement64(&boot_rng_anchor_failures);
        return;
    }
    boot_rng_anchor_kind = kind;
    boot_rng_anchor_thread = GetCurrentThreadId();
    boot_rng_anchor_elapsed = now >= boot_started ? now - boot_started : UINT64_MAX;
    boot_rng_anchor_applied = 1;
}

/* ---- Arming ---- */

/* mask: bit 0 a script run, bit 1 an event, bit 2 an action. */
static int boot_rng_anchor_arm(uint64_t seed, unsigned mask) {
    /* A loading-UI reload reruns the configuration: accept only that exact repeat once armed. */
    if (boot_rng_anchor_armed) {
        return stats.active && boot_rng_anchor_seed == seed && boot_rng_anchor_mask == mask;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !seed || !mask || mask > 7) {
        return 0;
    }
    boot_rng_anchor_seed = seed;
    boot_rng_anchor_mask = mask;
    InterlockedExchange(&boot_rng_anchor_armed, 1);
    return 1;
}

/* ---- Status row ---- */

static int boot_rng_anchor_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", boot_rng_anchor_armed);
    status_uint(&row, "mask", boot_rng_anchor_mask);
    status_int(&row, "applied", boot_rng_anchor_applied);
    status_uint(&row, "kind", boot_rng_anchor_kind);
    status_hex64(&row, "seed", boot_rng_anchor_seed);
    status_hex64(&row, "before", boot_rng_anchor_before);
    status_uint(&row, "thread", boot_rng_anchor_thread);
    status_u64(&row, "elapsed", boot_rng_anchor_elapsed);
    status_i64(&row, "failures", boot_rng_anchor_failures);
    status_i64(&row, "late", boot_rng_anchor_late);
    return status_end(&row);
}
