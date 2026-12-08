/* Faction notices, Lua surface: gate.faction_notices(1) arms the module (players/factions/faction_notices.h).
 * After gate.shared_listeners(1), before the first tick: a company notice about player k's ship, or in
 * factions mode about its company, is player k's.
 * Turn on: native_gate_faction_notices (on by default).
 * History: docs/native/history/faction_notices.md */

/* ---- Arming ---- */

/* 1, or 0 and why it refused. */
static int lua_faction_notices(lua_State *L) {
    const int ok = p_lua_tonumber(L, 1) == 1.0 && accept_ui() && fnot_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, fnot_stage, strlen(fnot_stage));
    return 2; /* why it refused */
}
