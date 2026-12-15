/* Scan mode, Lua surface: arming, the status row, and two calls for scripted tests.
 * The probe arms presentation/ui/scan_mode.h; the UI replay's ops and the bots start and diagnose scans.
 * Turn on: native_gate_scan_mode (on in every session).
 * History: docs/native/history/scan_mode.md */

#ifndef X4MP_RUST_SCAN_MODE /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread).
 *   lua_scan_mode(1)          the probe, after the stock slots and the UI replay; 1 armed
 *   lua_scan_mode_status()    the probe: the SCAN_MODE row
 *   lua_scan_start()          the replay core's op 'scan_start' and the bots: this client's player starts the
 *                             scan of its target as the UI's scan action does; 1 captured for the replay
 *   lua_scan_diag()           the replay core and the bots: what X4's can-scan test finds, as text */

/* ---- Arming and status ---- */

static int lua_scan_mode(lua_State *L) {
    if (!scm_armed) {
        scm_hud.wanted = p_lua_tonumber(L, 2) == 1.0;
    }
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && scm_arm());
    return 1;
}
static int lua_scan_mode_status(lua_State *L) {
    char text[2048];
    text[0] = 0;
    int n = srow_done("scan_mode_status", text, sizeof(text), scm_status(text, sizeof(text)));
    if (n > 0) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Scripted tests ---- */

/* A run without a person: the scan action's key needs the UI to have offered it first. */
static int lua_scan_start(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && scm_scan_script());
    return 1;
}
static int lua_scan_diag(lua_State *L) {
    char text[256];
    int n = accept_ui() ? scm_scan_diag(text, sizeof(text)) : 0;
    if (n > 0 && (size_t)n < sizeof(text)) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/scan_mode/rust_check.h"
#endif
#else
#include "presentation/ui/scan_mode/rust_lua.h"
#endif
