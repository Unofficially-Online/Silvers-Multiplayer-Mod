/* Region RNG (Lua): gate.region_rng(mode), gate.region_rng_status() and gate.region_rng_row(i)
 * (determinism/random/region_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/region_rng.md */

#ifndef X4MP_RUST_REGION_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 1 keys every Region::Move, 0 observes (the same keys and rows, no write). */
static int lua_region_rng(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (mode == 0.0 || mode == 1.0)
                                ? region_rng_arm(mode == 1.0 ? REGION_RNG_KEY : REGION_RNG_OBSERVE)
                                : 0);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_region_rng_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("region_rng_status", out, sizeof(out),
                      accept_ui() ? region_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_region_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = region_rng_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/region_rng/rust_check.h"
#endif
#else
#include "determinism/random/region_rng/rust_lua.h"
#endif
