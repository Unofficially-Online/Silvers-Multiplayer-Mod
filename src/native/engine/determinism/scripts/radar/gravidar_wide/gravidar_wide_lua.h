/* Gravidar wide, Lua functions: gate.gravidar_wide([mode]) arms it before the first admitted frame;
 * gravidar_wide_status() reads it; gravidar_wide_plans(0 | 1) chooses whether the sort keeps its plans.
 * Module: determinism/scripts/radar/gravidar_wide.h. */

#ifndef X4MP_RUST_GRAVIDAR_WIDE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on and status ---- */

/* native_gate_gravidar_wide: 'wide' (also when none is given: wide-range units applied after the sector's
 * last pair check) or 'sort' (zone groups in portable order). */
static int lua_gravidar_wide(lua_State *L) {
    size_t size = 0;
    const char *mode = p_lua_tolstring(L, 1, &size);
    int value = !mode || (size == 4 && !memcmp(mode, "wide", 4)) ? GWIDE_MODE_WIDE
                : size == 4 && !memcmp(mode, "sort", 4)          ? GWIDE_MODE_SORT
                                                                 : GWIDE_MODE_OFF;
    p_lua_pushnumber(L, value != GWIDE_MODE_OFF && gwide_arm(value, gravidar_installed));
    return 1;
}
static int lua_gravidar_wide_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("gravidar_wide_status", out, sizeof(out),
                      accept_ui() ? gwide_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Plans ---- */

/* native_gate_gravidar_plans: 0 every sort plans every sector anew (measurement), 1 the kept plans
 * (the gate's own value). */
static int lua_gravidar_wide_plans(lua_State *L) {
    const double n = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && (n == 0 || n == 1);
    if (ok) {
        gwide_plan_on = (int)n;
        gwide_plan_flush();
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_wide/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_wide/rust_lua.h"
#endif
