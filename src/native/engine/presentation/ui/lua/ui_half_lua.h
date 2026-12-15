/* Configure the optional map update limit and read its counters. */
static int lua_ui_half(lua_State *L) {
    p_lua_pushnumber(L, uhf_install((unsigned)p_lua_tonumber(L, 1)));
    return 1;
}
static int lua_ui_half_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("ui_half_status", out, sizeof(out), accept_ui() ? uhf_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
