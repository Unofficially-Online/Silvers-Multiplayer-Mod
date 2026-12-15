/* Move RNG (Lua): gate.move_rng(1), gate.body_clock(1), gate.body_clock_observe(1), their rows and
 * gate.move_rng_status() (determinism/random/move_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/move_rng.md */

#ifndef X4MP_RUST_MOVE_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Move RNG ---- */

/* gate.move_rng(1): the station people's and the signal leaks' Moves on their own word. */
static int lua_move_rng(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && on == 1 && mrng_arm());
    return 1;
}
static int lua_move_rng_rows(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && mrng_rows_arm());
    return 1;
}
static int lua_move_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = mrng_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Body clock ---- */

static int lua_body_clock_rows(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && bclk_arm(1, 0));
    return 1;
}
/* gate.body_clock(1): the station people's animation times from the simulation's clock. */
static int lua_body_clock(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && on == 1 && bclk_arm(0, 1));
    return 1;
}
/* gate.body_clock_observe(1): animations without a noted play are answered by that clock too. */
static int lua_body_clock_observe(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    const int ok =
            accept_ui() && on == 1 && bclk_installed && InterlockedCompareExchange(&bclk_clock_on, 0, 0);
    if (ok) {
        InterlockedExchange(&bclk_observe_on, 1);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* Observe (1) or apply (2) the shared end time for animations started at load. */
static int lua_body_clock_load(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && bclk_load_arm((int)mode));
    return 1;
}
static int lua_body_clock_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = bclk_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Status ---- */

static int lua_move_rng_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("move_rng_status", out, sizeof(out), accept_ui() ? mrng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/move_rng/rust_check.h"
#endif
#else
#include "determinism/random/move_rng/rust_lua.h"
#endif
