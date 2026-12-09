/* Order drag, Lua surface: gate.order_drag_arm(), gate.order_drag(ship, number, component, x, y, z).
 * The UI replay core arms presentation/ui/menus/order_drag.h when a drag first needs it, then sets the place.
 * Turn on: with the UI replay's drag (native_gate_ui_replay; on in every session).
 * History: docs/native/history/order_drag.md */

#ifndef X4MP_RUST_ORDER_DRAG /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_ui_replay_core.lua, UI thread).
 *   lua_order_drag_arm()          1 armed, and odrag_why: the arming step that failed, or "-"
 *   lua_order_drag(ship, number, component, x, y, z)
 *                                 every frame of a drag: 1 the order is drawn there from now on, 0 not;
 *                                 with no order it is taken back. Second result: the map's drawings so far */

/* ---- Lua bindings ---- */

static int lua_order_drag_arm(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && odrag_arm());
    p_lua_pushlstring(L, odrag_why, strlen(odrag_why));
    return 2;
}
static int lua_order_drag(lua_State *L) {
    const double ship = p_lua_tonumber(L, 1), index = p_lua_tonumber(L, 2), at = p_lua_tonumber(L, 3);
    float place[3];
    int taken = 0, fine = accept_ui();
    for (int i = 0; i < 3; i++) {
        const double v = p_lua_tonumber(L, 4 + i);
        if (!isfinite(v) || fabs(v) > 1e9) {
            fine = 0;
        }
        place[i] = fine ? (float)v : 0.0f;
    }
    if (!fine || !(ship >= 1 && ship < 9007199254740992.0 && at >= 1 && at < 9007199254740992.0 &&
                   index >= 0 && index < 100000 && floor(index) == index)) {
        odrag_clear();
    } else {
        taken = odrag_set((uint64_t)ship, (unsigned)index, (uint64_t)at, place);
    }
    p_lua_pushnumber(L, taken);
    p_lua_pushnumber(L, (double)odrag_drawn);
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/menus/order_drag/rust_check.h"
#endif
#else
#include "presentation/ui/menus/order_drag/rust_lua.h"
#endif
