/* Arm the standing point or observe the original one. Expose status and optional sample rows. */
static int lua_talk_look(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && tlook_arm((int)mode));
    return 1;
}
static int lua_talk_look_rows(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && tlook_rows_arm());
    return 1;
}
static int lua_talk_look_row(lua_State *L) {
    char out[400];
    double cursor = p_lua_tonumber(L, 1);
    uint64_t next = 0;
    int n = accept_ui() && isfinite(cursor) && cursor >= 0 && floor(cursor) == cursor
                    ? tlook_row_text((uint64_t)cursor, out, sizeof(out), &next)
                    : 0;
    if (!n) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    p_lua_pushnumber(L, (double)next);
    return 2;
}
static int lua_talk_look_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("talk_look_status", out, sizeof(out), accept_ui() ? tlook_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
