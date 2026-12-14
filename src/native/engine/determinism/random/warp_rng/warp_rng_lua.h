/* Warp RNG (Lua): gate.warp_rng(mode), gate.warp_rng_status() and gate.warp_rng_row(i)
 * (determinism/random/warp_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/warp_rng.md */

#ifndef X4MP_RUST_WARP_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 'split' or 'observe'. */
static int lua_warp_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "split", 5)     ? WR_SPLIT
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? WR_OBSERVE
                                                                 : WR_OFF;
    p_lua_pushnumber(L, m != WR_OFF && wr_arm(m));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_warp_rng_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = srow_done("warp_rng_status", out, sizeof(out), accept_ui() ? wr_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_warp_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[2048];
    int n = 0; /* a watch row with its frame, own/up and rel: about 1450 characters */
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = wr_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/warp_rng/rust_check.h"
#endif
#else
#include "determinism/random/warp_rng/rust_lua.h"
#endif
