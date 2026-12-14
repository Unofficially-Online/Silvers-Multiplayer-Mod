/* Island order (Lua): gate.island_order() and gate.island_order_status()
 * (determinism/physics/island_order.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/island_order.md */

#ifndef X4MP_RUST_ISLAND_ORDER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* 1 armed, 0 refused. */
static int lua_island_order(lua_State *L) {
    p_lua_pushnumber(L, iorder_arm());
    return 1;
}
static int lua_island_order_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("island_order_status", out, sizeof(out),
                      accept_ui() ? iorder_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/island_order/rust_check.h"
#endif
#else
#include "determinism/physics/island_order/rust_lua.h"
#endif
