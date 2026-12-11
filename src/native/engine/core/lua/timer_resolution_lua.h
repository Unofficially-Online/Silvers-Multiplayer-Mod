/* Timer resolution (Lua): gate.timer_resolution, full_speed and timer_resolution_status.
 * core/gate.c includes this file at the place these functions had in the unit (core/timer_resolution.h).
 * History: docs/native/history/timer_resolution.md */

#ifndef X4MP_RUST_TIMER_RESOLUTION /* the C Lua methods; Rust: rust_lua.h */
static int lua_timer_resolution(lua_State *L) {
    double ms = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(ms) && ms >= 1 && ms <= 15 && floor(ms) == ms &&
                                timer_resolution_arm((unsigned)ms));
    return 1;
}
/* The flags set, 0 when Windows refuses. */
static int lua_full_speed(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? (double)full_speed_arm() : 0);
    return 1;
}
static int lua_timer_resolution_status(lua_State *L) {
    char out[64];
    int n = accept_ui() ? timer_resolution_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/timer_resolution/rust_check.h"
#endif
#else
#include "core/timer_resolution/rust_lua.h"
#endif
