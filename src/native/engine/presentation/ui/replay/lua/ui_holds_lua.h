/* UI holds, Lua surface: gate.ui_holds(1), gate.ui_holds_status().
 * The probe arms presentation/ui/replay/ui_holds.h before the first tick and reads its row.
 * Turn on: native_gate_ui_holds (on in every session).
 * History: docs/native/history/ui_holds.md */

#ifndef X4MP_RUST_UI_HOLDS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_ui_holds(1)           what a client's UI refers to holds no temporary component; 1 armed
 *   lua_ui_holds_status()     the UI_HOLDS row and UI_HOLDS_ARMED */

/* ---- Lua bindings ---- */

static int lua_ui_holds(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && on == 1 && uih_arm());
    return 1;
}
static int lua_ui_holds_status(lua_State *L) {
    char out[192];
    out[0] = 0;
    int n = srow_done("ui_holds_status", out, sizeof(out), accept_ui() ? uih_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/replay/ui_holds/rust_check.h"
#endif
#else
#include "presentation/ui/replay/ui_holds/rust_lua.h"
#endif
