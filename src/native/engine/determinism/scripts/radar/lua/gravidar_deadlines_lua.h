/* Gravidar deadlines, Lua functions: gate.gravidar_deadlines() arms the sector factor-pass deadlines, their
 * keyed draws and the unit times at admission, before the load; gravidar_deadlines_status() reads them.
 * Module: determinism/scripts/radar/gravidar_deadlines.h. */

#ifndef X4MP_RUST_GRAVIDAR_DEADLINES /* the C Lua methods; Rust: rust_lua.h */
static int lua_gravidar_deadlines(lua_State *L) {
    p_lua_pushnumber(L, gdl_arm());
    return 1;
}
static int lua_gravidar_deadlines_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("gravidar_deadlines_status", out, sizeof(out),
                      accept_ui() ? gdl_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_deadlines/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_deadlines/rust_lua.h"
#endif
