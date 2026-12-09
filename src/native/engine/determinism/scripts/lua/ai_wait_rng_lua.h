/* AI wait RNG, Lua functions: gate.ai_wait_rng() arms it before the load; _status() and _row(index) read it.
 * Module: determinism/scripts/ai_wait_rng.h. */

#ifndef X4MP_RUST_AI_WAIT_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_ai_wait_rng(lua_State *L) {
    p_lua_pushnumber(L, ai_wait_arm());
    return 1;
}

/* ---- Status and rows ---- */

static int lua_ai_wait_rng_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("ai_wait_rng_status", out, sizeof(out),
                      accept_ui() ? ai_wait_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_ai_wait_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = ai_wait_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/ai_wait_rng/rust_check.h"
#endif
#else
#include "determinism/scripts/ai_wait_rng/rust_lua.h"
#endif
