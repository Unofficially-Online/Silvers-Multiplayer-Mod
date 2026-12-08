/* Highway players (Lua): gate.highway_players and gate.highway_players_status
 * (determinism/navigation/highway_players.h). The probe (tools/dev/native_gate_probe.lua) calls them on the
 * UI thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/highway_players.md */

/* ---- Arming and status ---- */

/* gate.highway_players(): before the snapshot load; 1 armed. */
static int lua_highway_players(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && hwp_arm());
    return 1;
}
/* gate.highway_players_status(): the HIGHWAY_PLAYERS row, or nil. */
static int lua_highway_players_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? hwp_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
