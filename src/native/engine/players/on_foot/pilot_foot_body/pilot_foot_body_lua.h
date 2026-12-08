/* Foot bodies, Lua surface: gate.pilot_foot_bodies() (players/on_foot/pilot_foot_body.h). The probe arms it
 * after gate.pilot_foot and the stock slots, before the first tick.
 * Turn on: native_gate_pilot_foot_bodies (on by default).
 * History: docs/native/history/pilot_foot_body.md */

/* ---- Arming ---- */

/* gate.pilot_foot_bodies(): slots 2..N's players into their seats' rooms on every client
 * (players/on_foot/pilot_foot_body.h). After gate.pilot_foot and the stock slots, before the first tick. 1,
 * or 0 and the reason. */
static int lua_pilot_foot_bodies(lua_State *L) {
    pstk_arm_refuse("thread");
    int ok = accept_ui() && pfbody_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
    return 2;
}
