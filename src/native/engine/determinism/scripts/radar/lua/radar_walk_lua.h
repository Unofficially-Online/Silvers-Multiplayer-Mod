/* Radar walk, Lua functions: gate.radar_walk(1 on | 2 check | 3 lean | 4 lean_check) arms it before
 * the first step; radar_walk_status() reads it. Module: determinism/scripts/radar/radar_walk.h. */

#ifndef X4MP_RUST_RADAR_WALK /* the C Lua methods; Rust: rust_lua.h */
static int lua_radar_walk(lua_State *L) {
    const double m = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (m == 1 || m == 2 || m == 3 || m == 4) && rwalk_arm((int)m));
    return 1;
}
static int lua_radar_walk_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("radar_walk_status", out, sizeof(out), rwalk_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/radar_walk/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/radar_walk/rust_lua.h"
#endif
