/* Shape order (Lua): gate.shape_order(mode), gate.shape_keep(on), gate.shape_order_status() and
 * gate.shape_order_row(i) (determinism/physics/shape_order.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/shape_order.md */

#ifndef X4MP_RUST_SHAPE_ORDER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 'place' (the switch's true), 'wait' or 'sync'. */
static int lua_shape_order(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "place", 5)  ? SORDER_PLACE
            : mode && length == 4 && !memcmp(mode, "wait", 4) ? SORDER_WAIT
            : mode && length == 4 && !memcmp(mode, "sync", 4) ? SORDER_SYNC
                                                              : SORDER_OFF;
    p_lua_pushnumber(L, m != SORDER_OFF && sorder_arm(m));
    return 1;
}
/* on: native_gate_shape_keep; 1 set. */
static int lua_shape_keep(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && sorder_keep(on != 0.0));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_shape_order_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("shape_order_status", out, sizeof(out),
                      accept_ui() ? sorder_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_shape_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[160];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = sorder_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/shape_order/rust_check.h"
#endif
#else
#include "determinism/physics/shape_order/rust_lua.h"
#endif
