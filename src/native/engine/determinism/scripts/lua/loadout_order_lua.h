/* Loadout order, Lua functions: gate.loadout_order(mode[, from, to]) arms it before the snapshot load, mode
 * 'observe' or 'canonical', with rows for the ticks from..to; _status() and _row(index) read it.
 * Module: determinism/scripts/loadout_order.h. */

#ifndef X4MP_RUST_LOADOUT_ORDER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_loadout_order(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 9 && !memcmp(mode, "canonical", 9) ? LL_CANONICAL
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? LL_OBSERVE
                                                                 : -1;
    double from = p_lua_tonumber(L, 2), to = p_lua_tonumber(L, 3);
    int window = 1;
    if (isfinite(from) && isfinite(to) && to > 0) {
        window = from >= 1 && to >= from && to < 9007199254740992.0 && floor(from) == from &&
                 floor(to) == to && ll_window((uint64_t)from, (uint64_t)to);
    }
    p_lua_pushnumber(L, m > 0 && window && ll_arm(m));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_loadout_order_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? ll_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_loadout_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = ll_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/loadout_order/rust_check.h"
#endif
#else
#include "determinism/scripts/loadout_order/rust_lua.h"
#endif
