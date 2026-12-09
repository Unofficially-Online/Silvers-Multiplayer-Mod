/* Undock screen, Lua surface: gate.undock_screen(1), gate.undock_screen_status().
 * The probe arms presentation/ui/undock_screen.h once the pilot modules are armed and reads its row.
 * Turn on: native_gate_undock_screen (on in every session).
 * History: docs/native/history/undock_screen.md */

#ifndef X4MP_RUST_UNDOCK_SCREEN /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_undock_screen(1)          1 armed
 *   lua_undock_screen_status()    the UNDOCK_SCREEN row */

/* ---- Lua bindings ---- */

static int lua_undock_screen(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && udscr_arm());
    return 1;
}
static int lua_undock_screen_status(lua_State *L) {
    char out[320];
    out[0] = 0;
    int n = srow_done("undock_screen_status", out, sizeof(out), udscr_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/undock_screen/rust_check.h"
#endif
#else
#include "presentation/ui/undock_screen/rust_lua.h"
#endif
