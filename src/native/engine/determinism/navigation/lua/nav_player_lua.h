/* Player navigation upkeep (Lua): gate.nav_player and gate.nav_player_status
 * (determinism/navigation/nav_player.h). The probe (tools/dev/native_gate_probe.lua) calls them on the UI
 * thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/nav_player.md */

#ifndef X4MP_RUST_NAV_PLAYER /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.nav_player(): after nav_cadence, before the first frame; 1 armed. */
static int lua_nav_player(lua_State *L) {
    p_lua_pushnumber(L, nav_player_arm());
    return 1;
}
/* gate.nav_player_status(): the module's status row, or nil. */
static int lua_nav_player_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("nav_player_status", out, sizeof(out),
                      accept_ui() ? nav_player_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/nav_player/rust_check.h"
#endif
#else
#include "determinism/navigation/nav_player/rust_lua.h"
#endif
