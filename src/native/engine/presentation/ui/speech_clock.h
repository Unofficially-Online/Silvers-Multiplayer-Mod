/* Speech clock: the clock that times NPC speech lines starts the session at one value on every client.
 * Each client's boot adds a different time to X4's unpaused clock, and a line's end compared at another
 * magnitude can round to another frame. So right before tick 1's frame the clock is set to one value.
 * Turn on: native_gate_speech_clock (on in every session). Stop reason 196 when X4's code changed.
 * Limits: forward only; a clock already past the value refuses. A joiner takes the saver's clock instead.
 * History: docs/native/history/speech_clock.md */

/* Entry points (callers in core/gate.c unless named;
 * the Lua surface is presentation/ui/lua/speech_clock_lua.h).
 *   sclock_arm()                  gate.speech_clock: at arming (UI thread), before the first tick
 *   sclock_tick()                 every gate tick (main thread, no frame running): else stop SCLOCK_STOP
 *   sclock_frame()                gate_original_once, right before a frame runs: the one set before tick 1
 *   sclock_status(out, capacity)  gate.speech_clock_status: the SPEECH_CLOCK row
 *   sclock_read(), sclock_set     session/join/join.h: a joiner's admission writes the saver's clock */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_speech_clock   default on. Nothing is restored at the stop: the clock only runs on. */

/* ---- X4's clock and its four access sites ---- */

#define SCLOCK_CLOCK 0x6b60e48u
#define SCLOCK_LOCK 0x6b60e10u
#define SCLOCK_VALUE 65536.0
#define SCLOCK_STOP 196u /* docs/LOCKSTEP-REGISTRY.txt */
#define SCLOCK_SITES 4u
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
#ifndef SCLOCK_OWN_PLATFORM
static const uint32_t sclock_site[SCLOCK_SITES]={0x561392u,0x5640d4u,0xfa3352u,0xfa335eu};
/* movsd xmm6,[rip+d] (reads) and movsd xmm0,[rip+d] / movsd [rip+d],xmm0 (the update), d naming SCLOCK_CLOCK. */
static const unsigned char sclock_code[SCLOCK_SITES][4]={{0xf2,0x0f,0x10,0x35},{0xf2,0x0f,0x10,0x35},{0xf2,0x0f,0x10,0x05},{0xf2,0x0f,0x11,0x05}};
#endif
// clang-format on

/* ---- State (UI thread at arming; main thread afterwards; a joiner's admission) ---- */

static int sclock_armed, sclock_set;
static uint64_t sclock_set_tick, sclock_before_bits;
static volatile LONG64 sclock_failures;
static const char *sclock_stage = "idle";

/* ---- Pins ---- */

/* 1 when the four instructions still read or write the clock: their opcode and their displacement. */
static int sclock_pins(void) {
    for (unsigned i = 0; i < SCLOCK_SITES; i++) {
        unsigned char code[8];
        int32_t d;
        if (!read_local(X4P(sclock_site[i]), code, sizeof(code)) || memcmp(code, sclock_code[i], 4)) {
            return 0;
        }
        memcpy(&d, code + 4, 4);
        if (X4REL(sclock_site[i] + 8u, d) != SCLOCK_CLOCK) {
            return 0;
        }
    }
    return 1;
}

/* ---- Arming and the per-tick check ---- */

static double sclock_read(void) {
    double v = 0;
    read_local(X4P(SCLOCK_CLOCK), &v, sizeof(v));
    return v;
}
/* Arm (UI thread, before the first tick); the clock is set by the first gated frame. */
static int sclock_arm(void) {
    if (sclock_armed) {
        return stats.active != 0;
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!sclock_pins()) {
        sclock_stage = "pins";
        return 0;
    }
    sclock_armed = 1;
    sclock_stage = "armed";
    return 1;
}
static int sclock_below(double value) {
    return isfinite(value) && value >= 0 && value < SCLOCK_VALUE;
}
/* Gate tick (main thread, no frame running): the pins on every one; until the set, the clock still below the
 * value. */
static int sclock_tick(void) {
    if (InterlockedCompareExchange64(&sclock_failures, 0, 0)) {
        return 0;
    }
    if (!sclock_pins()) {
        sclock_stage = "pins_changed";
        InterlockedIncrement64(&sclock_failures);
        return 0;
    }
    if (sclock_set) {
        return 1;
    }
    const double before = sclock_read();
    if (sclock_below(before)) {
        return 1;
    }
    memcpy(&sclock_before_bits, &before, 8);
    sclock_stage = "past_value";
    InterlockedIncrement64(&sclock_failures);
    return 0;
}

/* ---- The one set before tick 1 ---- */

/* Right before a frame runs: the set, once, when that frame is a step's (tick 1's, or a resumed session's
 * first). Boot, loading and render-only frames run with issued == completed. A refusal leaves the clock
 * alone; the next gate tick stops. */
static void sclock_frame(void) {
    if (!sclock_armed || sclock_set || !stats.active || stats.issued <= stats.completed) {
        return;
    }
    if (InterlockedCompareExchange64(&sclock_failures, 0, 0)) {
        return;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(SCLOCK_LOCK));
    EnterCriticalSection(lock);
    const double before = *(volatile double *)(X4P(SCLOCK_CLOCK));
    const int ok = sclock_below(before);
    if (ok) {
        *(volatile double *)(X4P(SCLOCK_CLOCK)) = SCLOCK_VALUE;
    }
    LeaveCriticalSection(lock);
    memcpy(&sclock_before_bits, &before, 8);
    if (!ok) {
        sclock_stage = "past_value";
        InterlockedIncrement64(&sclock_failures);
        return;
    }
    sclock_set = 1;
    sclock_set_tick = stats.issued;
    sclock_stage = "set";
}

/* ---- Status ---- */

static int sclock_status(char *out, size_t capacity) {
    double now = sclock_read();
    uint64_t bits;
    memcpy(&bits, &now, 8);
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", sclock_armed);
    status_int(&row, "set", sclock_set);
    status_u64(&row, "set_tick", sclock_set_tick);
    status_hex64(&row, "before", sclock_before_bits);
    status_hex64(&row, "clock", bits);
    status_text(&row, "stage", sclock_stage);
    status_i64(&row, "failures", sclock_failures);
    return status_end(&row);
}
