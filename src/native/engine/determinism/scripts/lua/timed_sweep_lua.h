/* Timed sweep, Lua functions: gate.timed_sweep(1 on | 2 observe) arms it before the first tick, on the frame
 * thread; _status() and _row(index) read it.
 * Module: determinism/scripts/timed_sweep.h. */

#ifndef X4MP_RUST_TIMED_SWEEP /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_timed_sweep(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && tsw_arm((int)mode));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_timed_sweep_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("timed_sweep_status", out, sizeof(out), accept_ui() ? tsw_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_timed_sweep_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = index >= 0 ? tsw_row_text((uint64_t)index, out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/timed_sweep/rust_check.h"
#endif
#else
#include "determinism/scripts/timed_sweep/rust_lua.h"
#endif
