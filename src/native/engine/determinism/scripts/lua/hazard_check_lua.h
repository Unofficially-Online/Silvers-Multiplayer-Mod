/* Hazard check, Lua functions: gate.hazard_check() puts every client's hazard check and its warning click on
 * the tick grid; _status() reads it. Call it on the UI thread before the first admitted frame, after the
 * player timer.
 * Module: determinism/scripts/hazard_check.h. */

#ifndef X4MP_RUST_HAZARD_CHECK /* the C Lua methods; Rust: rust_lua.h */
static int lua_hazard_check(lua_State *L) {
    p_lua_pushnumber(L, hzc_arm());
    return 1;
}
static int lua_hazard_check_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("hazard_check_status", out, sizeof(out),
                      accept_ui() ? hzc_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/hazard_check/rust_check.h"
#endif
#else
#include "determinism/scripts/hazard_check/rust_lua.h"
#endif
