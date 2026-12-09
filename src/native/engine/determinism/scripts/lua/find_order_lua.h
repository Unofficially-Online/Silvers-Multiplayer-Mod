/* Find order, Lua functions: gate.find_order(mode) arms it before the load, mode FIND_ORDER_OBSERVE or
 * FIND_ORDER_SORT; _status() and _row(index) read it.
 * Module: determinism/scripts/find_order.h. */

#ifndef X4MP_RUST_FIND_ORDER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_find_order(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(mode) && (mode == FIND_ORDER_OBSERVE || mode == FIND_ORDER_SORT)
                                ? find_order_arm((int)mode)
                                : 0);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_find_order_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("find_order_status", out, sizeof(out),
                      accept_ui() ? find_order_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_find_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = find_order_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/find_order/rust_check.h"
#endif
#else
#include "determinism/scripts/find_order/rust_lua.h"
#endif
