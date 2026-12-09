/* Event RNG (Lua): gate.event_rng(mode, from, to), gate.event_rng_status() and gate.event_rng_row(i)
 * (determinism/random/event_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/event_rng.md */

#ifndef X4MP_RUST_EVENT_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 'key' or 'observe'; from..to: a tick window, optional. After event_order arms. */
static int lua_event_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 3 && !memcmp(mode, "key", 3)       ? EVENT_RNG_KEY
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? EVENT_RNG_OBSERVE
                                                                 : -1;
    double from = p_lua_tonumber(L, 2), to = p_lua_tonumber(L, 3);
    int window = 1;
    if (isfinite(from) && isfinite(to) && to > 0) {
        window = from >= 1 && to >= from && to < 9007199254740992.0 && floor(from) == from &&
                 floor(to) == to && event_rng_window((uint64_t)from, (uint64_t)to);
    }
    p_lua_pushnumber(L, m > 0 && window && event_rng_arm(m, event_order_armed && event_order_installed));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_event_rng_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("event_rng_status", out, sizeof(out),
                      accept_ui() ? event_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_event_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[320];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = event_rng_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/event_rng/rust_check.h"
#endif
#else
#include "determinism/random/event_rng/rust_lua.h"
#endif
