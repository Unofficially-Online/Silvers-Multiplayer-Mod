/* Pilot fresh, Lua surface: gate.pilot_fresh(1|0) (players/input/pilot_fresh.h); the probe turns it off
 * when the switch is false.
 * Turn on: native_gate_pilot_fresh = true (on unless false).
 * History: docs/native/history/pilot_fresh.md */

#ifndef X4MP_RUST_PILOT_FRESH /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.pilot_fresh(1|0): the steering cursor read again right before its report (pilot_fresh.h). */
static int lua_pilot_fresh(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok) {
        pfresh_on = on == 1.0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_fresh/rust_check.h"
#endif
#else
#include "players/input/pilot_fresh/rust_lua.h"
#endif
