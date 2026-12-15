/* Configure the local walking mouse record before the session starts. */
static int lua_foot_look(lua_State *L) {
    p_lua_pushnumber(L, pflook_arm((int)p_lua_tonumber(L, 1), used));
    return 1;
}
static int lua_foot_look_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    const int written = accept_ui() ? pflook_status(out, sizeof(out)) : 0;
    int n = srow_done("foot_look_status", out, sizeof(out), written);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
