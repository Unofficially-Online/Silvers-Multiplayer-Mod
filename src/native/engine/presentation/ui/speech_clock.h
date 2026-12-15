/* Speech clock: the clock that times NPC speech lines starts the session at one value on every client.
 * Each client's boot adds a different time to X4's unpaused clock, and a line's end compared at another
 * magnitude can round to another frame. So right before tick 1's frame the clock is set to one value.
 * Turn on: native_gate_speech_clock (on in every session). Stop reason 196 when X4's code changed.
 * Limits: forward only; a clock already past the value refuses. A joiner takes the saver's clock instead.
 * History: docs/native/history/speech_clock.md */

#ifndef X4MP_RUST_SPEECH_CLOCK /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named;
 * the Lua surface is presentation/ui/lua/speech_clock_lua.h).
 *   sclock_arm()                  gate.speech_clock: at arming (UI thread), before the first tick
 *   sclock_tick()                 every gate tick (main thread, no frame running): else stop SCLOCK_STOP
 *   sclock_frame()                gate_original_once, right before a frame runs: the one set before tick 1
 *   sclock_status(out, capacity)  gate.speech_clock_status: the SPEECH_CLOCK row
 *   sclock_read(), sclock_set     session/join/join.h: a joiner's admission writes the saver's clock */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_speech_clock   default on. Nothing is restored at the stop: the clock only runs on. */

#include "presentation/ui/speech_clock/types.h"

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

/* At the menu only, reset the previous unpaused speech clock before starting another session. Verify
 * the sites before acquiring the engine lock. */
static double sclock_again_reset(int gate_used) {
    if (gate_used || stats.active || sclock_armed || !sclock_pins()) {
        return -1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(SCLOCK_LOCK));
    EnterCriticalSection(lock);
    const double before = *(volatile double *)(X4P(SCLOCK_CLOCK));
    *(volatile double *)(X4P(SCLOCK_CLOCK)) = 0.0;
    LeaveCriticalSection(lock);
    return isfinite(before) ? before : -1;
}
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
#else
#include "presentation/ui/speech_clock/rust.h"
#endif
