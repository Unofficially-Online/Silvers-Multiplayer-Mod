/* Scan long, Lua surface: gate.scan_long(1), gate.scan_long_look(), gate.scan_long_status().
 * The probe arms presentation/ui/scan_long.h; the UI replay's op 'lrs_look' reads this client's charge.
 * Turn on: native_gate_scan_long (on in every session).
 * History: docs/native/history/scan_long.md */

#ifndef X4MP_RUST_SCAN_LONG /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread).
 *   lua_scan_long(1)          the probe, after the stock slots and the UI replay; 1 armed
 *   lua_scan_long_look()      tools/dev/native_gate_ui_replay_core.lua: this client's own charge as its
 *                             screen shows it
 *   lua_scan_long_status()    the probe and the replay core: SCAN_LONG and SCAN_LONG_ARMED */

/* ---- Lua bindings ---- */

static int lua_scan_long(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && scl_arm());
    return 1;
}
static int lua_scan_long_look(lua_State *L) {
    char text[192];
    double now = 0;
    int n = 0;
    if (accept_ui() && pnat_fn.time && pnat_fn.time(&now)) {
        n = scl_look(text, sizeof(text), stats.slot, now);
    }
    if (n > 0 && (size_t)n < sizeof(text)) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_scan_long_status(lua_State *L) {
    char text[1536];
    text[0] = 0;
    int n = srow_done("scan_long_status", text, sizeof(text), scl_status(text, sizeof(text)));
    if (n > 0) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/scan_long/rust_check.h"
#endif
#else
#include "presentation/ui/scan_long/rust_lua.h"
#endif
