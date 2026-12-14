/* Event order, Lua functions: gate.event_order() arms it and event_rows(ticks[, from]) its rows, before the
 * load; event_order_status() and event_order_row(index) read them.
 * Module: determinism/scripts/event_order.h. */

#ifndef X4MP_RUST_EVENT_ORDER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on and status ---- */

static int lua_event_order(lua_State *L) {
    p_lua_pushnumber(L, event_order_arm());
    return 1;
}
static int lua_event_order_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("event_order_status", out, sizeof(out),
                      accept_ui() ? event_order_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Rows ---- */

/* gate.event_rows(ticks[, from]): rows for from <= issued <= from+ticks (from 0: 1..ticks). */
static int lua_event_rows(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1), from = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, isfinite(ticks) && ticks >= 0 && ticks <= 600 && floor(ticks) == ticks &&
                                isfinite(from) && from >= 0 && from <= 4294967295.0 && floor(from) == from &&
                                event_order_rows_arm_from((unsigned)ticks, (uint64_t)from));
    return 1;
}
static int lua_event_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = event_order_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/event_order/rust_check.h"
#endif
#else
#include "determinism/scripts/event_order/rust_lua.h"
#endif
