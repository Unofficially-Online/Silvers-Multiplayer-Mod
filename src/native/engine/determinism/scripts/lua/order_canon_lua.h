/* Order canon, Lua functions: gate.order_canon(mode[, from, to]) arms it before the snapshot load and
 * address_order(tick) arms the address order census. Each has its _status() and _row(index).
 * Module: determinism/scripts/order_canon.h. */

#ifndef X4MP_RUST_ORDER_CANON /* the C Lua methods; Rust: rust_lua.h */
/* ---- Order canon ---- */

/* order_canon(mode, from, to): 'observe' or 'canonical'; the row window in ticks is optional. */
static int lua_order_canon(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 9 && !memcmp(mode, "canonical", 9) ? OC_CANONICAL
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? OC_OBSERVE
                                                                 : -1;
    double from = p_lua_tonumber(L, 2), to = p_lua_tonumber(L, 3);
    int window = 1;
    if (isfinite(from) && isfinite(to) && to > 0) {
        window = from >= 1 && to >= from && to < 9007199254740992.0 && floor(from) == from &&
                 floor(to) == to && oc_window((uint64_t)from, (uint64_t)to);
    }
    p_lua_pushnumber(L, m > 0 && window && oc_arm(m));
    return 1;
}
static int lua_order_canon_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? oc_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_order_canon_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = oc_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Address order (census) ---- */

/* address_order(tick): the macro and ware orders now and at that tick. */
static int lua_address_order(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    int ok = isfinite(tick) && tick >= 1 && tick <= 18000 && floor(tick) == tick;
    p_lua_pushnumber(L, ok && ao_arm((uint64_t)tick));
    return 1;
}
static int lua_address_order_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? ao_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_address_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui()) {
        ao_on_tick();
    }
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = ao_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/order_canon/rust_check.h"
#endif
#else
#include "determinism/scripts/order_canon/rust_lua.h"
#endif
