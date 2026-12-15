/* Arm after UI replay. Keep the failure reason available to the probe. */
static int lua_ui_plan_events(lua_State *L) {
    const int ok = accept_ui() && uipev_arm(p_lua_tonumber(L, 1) == 1.0);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, uipev.stage, strlen(uipev.stage));
    return 2;   /* why it refused */
}
