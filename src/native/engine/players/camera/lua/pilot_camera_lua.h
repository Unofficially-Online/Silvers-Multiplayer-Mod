/* Pilot camera, Lua surface: gate.pilot_camera_follow(), gate.pilot_camera(tick) and
 * gate.pilot_camera_status() (players/camera/pilot_camera.h): the prototype's arming, its step and its row.
 * Turn on: native_gate_pilot_camera_follow (off; not a session default).
 * History: docs/native/history/pilot_camera.md */

/* ---- Camera follow ---- */

/* gate.pilot_camera_follow(): arm camera follow (after gate.pilot_inputs). */
static int lua_pilot_camera_follow(lua_State *L) {
    p_lua_pushnumber(L, pilot_camera_arm());
    return 1;
}
/* gate.pilot_camera(tick): one follow step for this client's own slot ship; returns the stage (held, applied,
 * own_ship, waiting, not_possible, ...). */
static int lua_pilot_camera(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    const char *stage = "tick";
    if (isfinite(tick) && tick >= 1 && floor(tick) == tick && tick < 9007199254740992.0) {
        stage = pilot_camera_step((uint64_t)tick);
    }
    p_lua_pushlstring(L, stage, strlen(stage));
    return 1;
}
/* gate.pilot_camera_status(): its row, or nil. */
static int lua_pilot_camera_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? pilot_camera_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
