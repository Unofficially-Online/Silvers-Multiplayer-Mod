/* Timer resolution and full speed: wall-clock settings of this X4 process while the gate runs.
 * Full speed opts out of Windows power throttling, so a covered or minimized host keeps its clocks.
 * Turn on: native_gate_full_speed (session default on); native_gate_timer_resolution (1..15 ms) is off.
 * Limits: process-local and wall-clock only; no simulated value depends on either.
 * History: docs/native/history/timer_resolution.md */

#ifndef X4MP_RUST_TIMER_RESOLUTION /* the C module; Rust: src/native/rust/engine */
/* Entry points (the UI thread; the Lua methods are in core/lua/timer_resolution_lua.h).
 *   full_speed_arm()                       gate.full_speed(): the probe, once per session
 *   timer_resolution_arm(ms)               gate.timer_resolution(ms): the probe, after the start
 *   timer_resolution_restore()             at the stop (finish in core/gate.c)
 *   timer_resolution_status(out, size)     gate.timer_resolution_status(): "active=%d ms=%u" */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_full_speed         default on
 *   native_gate_timer_resolution   1..15 ms, default off (an experiment) */

#include "core/timer_resolution/types.h"

/* ---- Timer period (experiment) ---- */

/* A 1 ms process timer period through winmm, loaded at run time; released when the gate finishes. */
typedef unsigned(WINAPI *timer_period_fn)(unsigned);
static timer_period_fn timer_end_period;
static unsigned timer_period_ms;
static int timer_period_active;
static int timer_resolution_arm(unsigned ms) {
    if (timer_period_active) {
        return timer_period_ms == ms;
    }
    if (!stats.active || ms < 1 || ms > 15 || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    HMODULE winmm = LoadLibraryW(L"winmm.dll");
    if (!winmm) {
        return 0;
    }
    timer_period_fn begin = (timer_period_fn)(void *)GetProcAddress(winmm, "timeBeginPeriod");
    timer_end_period = (timer_period_fn)(void *)GetProcAddress(winmm, "timeEndPeriod");
    if (!begin || !timer_end_period || begin(ms)) {
        return 0; /* TIMERR_NOERROR is 0 */
    }
    timer_period_ms = ms;
    timer_period_active = 1;
    return 1;
}
static void timer_resolution_restore(void) {
    if (timer_period_active && timer_end_period && !timer_end_period(timer_period_ms)) {
        timer_period_active = 0;
    }
}

/* ---- Power throttling (full speed) ---- */

/* SetProcessInformation(ProcessPowerThrottling) on this process: execution speed and timer resolution
 * controlled and off (execution speed only before Windows 11). Returns the flags set (5 or 1), or 0. */
typedef BOOL(WINAPI *full_speed_set_fn)(HANDLE, int, LPVOID, DWORD);
static unsigned full_speed_flags;
static unsigned full_speed_arm(void) {
    if (full_speed_flags) {
        return full_speed_flags;
    }
    full_speed_set_fn set = (full_speed_set_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                                      "SetProcessInformation");
    if (!set) {
        return 0;
    }
    const unsigned masks[2] = {0x1u | 0x4u,
                               0x1u}; /* PROCESS_POWER_THROTTLING_EXECUTION_SPEED, _IGNORE_TIMER_RESOLUTION */
    for (unsigned i = 0; i < 2; i++) {
        full_speed_state s = {1u, masks[i], 0u}; /* version 1; controlled and off: never throttled */
        if (set(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &s, sizeof(s))) {
            return full_speed_flags = masks[i];
        }
    }
    return 0;
}

/* ---- Status row ---- */

static int timer_resolution_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "active=%d ms=%u", timer_period_active, timer_period_ms);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#else
#include "core/timer_resolution/rust.h"
#endif
