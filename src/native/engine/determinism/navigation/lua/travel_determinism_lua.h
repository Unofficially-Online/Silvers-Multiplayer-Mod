/* Travel determinism (Lua): gate.travel_determinism, gate.path_join_row and gate.travel_determinism_status
 * (determinism/navigation/travel_determinism.h). The probe (tools/dev/native_gate_probe.lua) calls them on
 * the UI thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/travel_determinism.md */

#ifndef X4MP_RUST_TRAVEL_DETERMINISM /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.travel_determinism(): before the first frame; 1 armed. */
static int lua_travel_determinism(lua_State *L) {
    p_lua_pushnumber(L, travel_arm());
    return 1;
}

/* ---- Rows and status ---- */

/* gate.path_join_row(min_us): the last pathing join's parts when it took at least min_us (the PATH_JOIN row),
 * else nil. */
static int lua_path_join_row(lua_State *L) {
    double us = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(us) && us >= 0) {
        n = travel_join_row((uint64_t)us, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.travel_determinism_status(): the module's status row, or nil. */
static int lua_travel_determinism_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("travel_determinism_status", out, sizeof(out),
                      accept_ui() ? travel_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/travel_determinism/rust_check.h"
#endif
#else
#include "determinism/navigation/travel_determinism/rust_lua.h"
#endif
