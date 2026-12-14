/* CPU home (Lua): gate.cpu_home and gate.cpu_home_status (core/cpu_home.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/cpu_home.md */

#ifndef X4MP_RUST_CPU_HOME /* the C Lua methods; Rust: rust_lua.h */
/* home: the cores with the large L3 cache; own: a core for the simulation thread. */
static int lua_cpu_home(lua_State *L) {
    char out[256];
    int n = 0;
    if (accept_ui()) {
        chome_arm((int)p_lua_tonumber(L, 1), (int)p_lua_tonumber(L, 2));
        n = chome_status(out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_cpu_home_status(lua_State *L) {
    char out[320];
    out[0] = 0;
    int n = srow_done("cpu_home_status", out, sizeof(out), accept_ui() ? chome_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/cpu_home/rust_check.h"
#endif
#else
#include "core/cpu_home/rust_lua.h"
#endif
