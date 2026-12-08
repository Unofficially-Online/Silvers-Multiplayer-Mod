/* Gravidar turn (candidate, excluded): the radar scans a 20th or 40th of the sectors without a player a pass.
 * X4's radar pass scans a tenth of the other sectors in turn, most of the radar thread's time in a step.
 * Rewrites the shift of X4's division (one byte) before each pass; the round robin's cursor model follows it.
 * Turn on: native_gate_gravidar_turn = 20 | 40, every client alike. Excluded: with gravidar_scanned it split
 * a battle. native_gate_gravidar_turn_test = N alternates this turn and X4's every N ticks (a measurement).
 * History: docs/native/history/gravidar_turn.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/gravidar_turn_lua.h.
 *   gturn_arm(divisor, every)        lua_gravidar_turn, UI thread before the first admitted frame
 *   gturn_frame()                    ai_sched_turn: gravidar_round_robin.h's ai_sched_frame, before the kick
 *   gturn_owned()                    every gate tick: the byte is ours, else the stop text !gturn_owned()
 *   gturn_overlaps(source, bytes)    the gate's copy helpers: other modules' fingerprints read X4's byte
 *   gturn_unpatch_copy(...)          the same helpers: X4's byte back into a copy
 *   gturn_restore()                  gravidar_players.h's restore, at the stop */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_turn        off (excluded) | 20 | 40: the divisor of the turn; needs the AI schedule
 *   native_gate_gravidar_turn_test   measurement: N ticks this turn, then N ticks X4's */

/* ---- The patch site ---- */

/* The immediate of `shr rsi,3` in Gravidar::Run: 3 is X4's count/10, 4 is count/20, 5 is count/40. */
#define GTURN_SHIFT 0x10aefe5u
#define GTURN_AT (GTURN_SHIFT + 3u)
static const unsigned char gturn_expect[4] = {0x48, 0xc1, 0xee, 0x03};
static unsigned gturn_divisor, gturn_every; /* 0: not armed */
static volatile LONG gturn_any; /* 1 while a shift other than X4's is in the code */
static unsigned char gturn_now = 3; /* the shift in X4's code now (MoveWorker) */
static uint64_t gturn_writes;
static int gturn_write(unsigned char shift) {
    unsigned char *at = X4P(GTURN_SHIFT) + 3;
    DWORD old, ignored;
    if (shift == gturn_now) {
        return 1;
    }
    if (*(volatile unsigned char *)at != gturn_now || !VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    InterlockedExchange(&gturn_any, 1);
    *(volatile unsigned char *)at = shift;
    gturn_now = shift;
    ++gturn_writes;
    const int ok = VirtualProtect(at, 1, old, &ignored) && FlushInstructionCache(GetCurrentProcess(), at, 1);
    if (shift == 3) {
        InterlockedExchange(&gturn_any, 0);
    }
    return ok;
}

/* ---- Per pass ---- */

/* ai_sched_frame, the worker idle and its cursor checked: the divisor of the pass about to be kicked. */
static int gturn_frame(void) {
    if (!gturn_divisor) {
        return 1;
    }
    const unsigned divisor = gturn_every && (stats.issued / gturn_every) & 1u ? 10u : gturn_divisor;
    if (!gturn_write(divisor == 40 ? 5 : divisor == 20 ? 4 : 3)) {
        return 0;
    }
    ai_sched_divisor = divisor;
    return 1;
}

/* ---- Ownership and copies of X4's byte ---- */

static int gturn_owned(void) {
    return !gturn_divisor || *(volatile unsigned char *)(X4P(GTURN_SHIFT) + 3) == gturn_now;
}
static int gturn_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&gturn_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source, *at = X4P(GTURN_SHIFT) + 3;
    return p <= at && p + bytes > at;
}
static void gturn_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!gturn_overlaps(source, bytes)) {
        return;
    }
    unsigned char *c = (unsigned char *)copy + (X4P(GTURN_SHIFT) + 3 - (const unsigned char *)source);
    if (*c == 4 || *c == 5) {
        *c = 3;
    }
}

/* ---- Arming and restore ---- */

/* A pass that still runs has made its division or makes X4's: the gate's model is over. */
static void gturn_restore(void) {
    if (!gturn_divisor) {
        return;
    }
    gturn_write(3);
    ai_sched_turn = NULL;
    ai_sched_divisor = 10;
    gturn_divisor = 0;
}
/* gate.gravidar_turn(divisor[, N]): the UI thread before the first admitted frame. */
static int gturn_arm(unsigned divisor, unsigned every) {
    if (gturn_divisor) {
        return stats.active && gturn_divisor == divisor && gturn_every == every;
    }
    if ((divisor != 20 && divisor != 40) || !stats.active || stats.issued ||
        GetCurrentThreadId() != ui_thread || gturn_now != 3) {
        return 0;
    }
    if (!hash_ok(X4P(GPLAY_RUN), GPLAY_RUN_SIZE, GPLAY_RUN_SHA) ||
        memcmp(X4P(GTURN_SHIFT), gturn_expect, 4)) {
        return 0;
    }
    gturn_every = every;
    gturn_divisor = divisor;
    ai_sched_turn = gturn_frame;
    return 1;
}
