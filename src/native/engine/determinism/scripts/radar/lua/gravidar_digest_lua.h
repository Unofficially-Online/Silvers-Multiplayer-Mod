/* Gravidar digest, Lua functions: gate.gravidar_digest([rows]) arms it, rows none or 0 for the digests only,
 * else the number of ticks with every unit change as a row. gravidar_digest_frame() takes the tick's digest
 * and answers the status row; gravidar_digest_row(index) reads a row.
 * Module: determinism/scripts/radar/gravidar_digest.h. */

#ifndef X4MP_RUST_GRAVIDAR_DIGEST /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_gravidar_digest(lua_State *L) {
    p_lua_pushnumber(L, gdig_arm(p_lua_tonumber(L, 1)));
    return 1;
}

/* ---- Frame and rows ---- */

static int lua_gravidar_digest_frame(lua_State *L) {
    char out[1024];
    int n = 0;
    if (accept_ui() && gdig_armed) {
        gdig_frame();
        n = gdig_status(out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_gravidar_digest_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = gdig_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_digest/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_digest/rust_lua.h"
#endif
