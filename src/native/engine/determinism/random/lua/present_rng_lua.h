/* Present RNG (Lua): gate.present_rng(mode), gate.present_rng_trace(first, last),
 * gate.present_rng_row(i) and gate.present_rng_status() (determinism/random/present_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/present_rng.md */

#ifndef X4MP_RUST_PRESENT_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: none or true (both entries), 'effect', 'combat' or 'hooks'; before the load, 1 armed. */
static int lua_present_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length); /* NULL for true or nothing: both entries */
    const int swap = !mode                                       ? 3
                     : length == 6 && !memcmp(mode, "effect", 6) ? 1
                     : length == 6 && !memcmp(mode, "combat", 6) ? 2
                     : length == 5 && !memcmp(mode, "hooks", 5)  ? 0
                                                                 : -1;
    p_lua_pushnumber(L, swap >= 0 && accept_ui() && prng_arm_mode((unsigned)swap));
    return 1;
}
/* A diagnostic: every effect call of ticks first..last as a row (kind 1). */
static int lua_present_rng_trace(lua_State *L) {
    const double first = p_lua_tonumber(L, 1), last = p_lua_tonumber(L, 2);
    int ok = 0;
    if (accept_ui() && isfinite(first) && isfinite(last) && first >= 1 && last >= first &&
        last < 9007199254740992.0) {
        prng_trace_first = (uint64_t)first;
        prng_trace_last = (uint64_t)last;
        ok = 1;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rows and status ---- */

static int lua_present_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = prng_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_present_rng_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("present_rng_status", out, sizeof(out),
                      accept_ui() ? prng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/present_rng/rust_check.h"
#endif
#else
#include "determinism/random/present_rng/rust_lua.h"
#endif
