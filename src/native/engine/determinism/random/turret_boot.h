/* Turret boot: no turret weapon-mode update before the first admitted step.
 * X4's update sets a turret's next update time with a draw from the thread's own RNG word. Seven ship
 * moves run before the first step, outside any keyed scope, so each client gave its turrets other times.
 * Until the first step the update is skipped: a turret keeps the time it was built with.
 * On in every session: native_gate_turret_boot = true (Windows gate).
 * Limits: a hot joiner's turret times are not in the join package.
 * History: docs/native/history/turret_boot.md */

#ifndef X4MP_RUST_TURRET_BOOT /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   tboot_arm()                   Lua gate.turret_boot(): before the load, on the UI thread
 *   tboot_check()                 core/gate.c, every gate tick: 0 stops with 257
 *   tboot_uninstall()             core/gate.c at the stop: X4's call back by compare-and-swap
 *   tboot_status(out, capacity)   Lua gate.turret_boot_status(): the TURRET_BOOT row
 *   tboot_update(manager, turret) called by X4: the turret pass's call, through the trampoline
 * The Lua methods are in determinism/random/lua/turret_boot_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_turret_boot   default on
 * Stop: 257 TBOOT_STOP_REASON, the call site is no longer ours (why site_lost). The arming refuses with
 * late, pins, page or site. */

#include "determinism/random/turret_boot/types.h"
static int tboot_armed, tboot_installed;
static const char *tboot_why = "-", *tboot_check_why = "-";
static unsigned char *tboot_page;
static unsigned char tboot_patched[5];
static volatile LONG64 tboot_calls, tboot_run, tboot_skipped, tboot_foreign;
static tboot_update_fn tboot_original_test; /* tests: X4's update */
/* Before the first admitted step: the boot frames and the load. */
static int tboot_before_steps(void) {
    return stats.active && (boot_phase != 3 || !stats.issued);
}
/* The site's target (the trampoline jumps here with X4's arguments). */
static void tboot_update(void *manager, void *turret) {
    const tboot_update_fn original =
            tboot_original_test ? tboot_original_test : (tboot_update_fn)(void *)(X4P(TBOOT_UPDATE));
    InterlockedIncrement64(&tboot_calls);
    if (tboot_installed && tboot_before_steps()) {
        InterlockedIncrement64(&tboot_skipped);
        return;
    }
    if (tboot_installed && stats.active && GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&tboot_foreign);
    } else {
        InterlockedIncrement64(&tboot_run);
    }
    original(manager, turret);
}
#include "determinism/random/turret_boot/c_kept.h"
/* gate.turret_boot(): before the snapshot load and the first admitted step, on the UI thread; 1 armed. */
static int tboot_arm(void) {
    if (tboot_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        tboot_why = "late";
        return 0;
    }
    if (!tboot_pins()) {
        tboot_why = "pins";
        return 0;
    }
    if (!tboot_install()) {
        return 0;
    }
    tboot_armed = 1;
    return 1;
}
static int tboot_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", tboot_installed);
    status_i64(&row, "calls", tboot_calls);
    status_i64(&row, "run", tboot_run);
    status_i64(&row, "skipped", tboot_skipped);
    status_i64(&row, "foreign", tboot_foreign);
    status_text(&row, "why", tboot_why);
    status_text(&row, "check", tboot_check_why);
    return status_end(&row);
}
#else
#include "determinism/random/turret_boot/rust.h"
#endif
