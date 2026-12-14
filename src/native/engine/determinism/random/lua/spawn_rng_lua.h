/* Spawn RNG (Lua): gate.spawn_rng(mode), gate.spawn_rng_status() and gate.spawn_rng_row(i)
 * (determinism/random/spawn_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/spawn_rng.md */

#ifndef X4MP_RUST_SPAWN_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 1 keys ship loadouts by the generator state the caller passed, 0 observes (the same keys and
 * rows, no write). Before the load. */
static int lua_spawn_rng(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (mode == 0.0 || mode == 1.0)
                                ? spawn_rng_arm(mode == 1.0 ? SPAWN_RNG_KEY : SPAWN_RNG_OBSERVE)
                                : 0);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_spawn_rng_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("spawn_rng_status", out, sizeof(out),
                      accept_ui() ? spawn_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_spawn_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        spawn_rng_job = join_jobs_find;
        n = spawn_rng_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/spawn_rng/rust_check.h"
#endif
#else
#include "determinism/random/spawn_rng/rust_lua.h"
#endif
