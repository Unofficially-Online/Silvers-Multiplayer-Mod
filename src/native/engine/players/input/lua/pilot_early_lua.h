/* Pilot early, Lua surface: gate.pilot_early(on) and gate.pilot_early_status() (players/input/pilot_early.h).
 * The probe sets it before the start and reads its row.
 * Turn on: native_gate_pilot_early (the launcher sets it in adaptive sessions).
 * History: docs/native/history/pilot_early.md */

#ifndef X4MP_RUST_PILOT_EARLY /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.pilot_early(on): records and UI events applied in the step their inputs arrive in
 * (players/input/pilot_early.h), so the relay may plan the pilot delay k+1; before the start, afterwards the
 * same value only. */
static int lua_pilot_early(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && pearly_configure(on == 1));
    return 1;
}
/* gate.pilot_early_status(): its row, or nil. */
static int lua_pilot_early_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    const int n = srow_done("pilot_early_status", out, sizeof(out), pearly_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_early/rust_check.h"
#endif
#else
#include "players/input/pilot_early/rust_lua.h"
#endif
