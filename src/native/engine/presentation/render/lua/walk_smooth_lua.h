/* Arm and inspect the walking clock before the first step. */
static int lua_walk_smooth(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, wsm_arm(wsm_mode_of(mode, length), used));
    return 1;
}
static int lua_walk_smooth_rows(lua_State *L) {
    p_lua_pushnumber(L, wsm_rows_arm(used));
    return 1;
}
static int lua_walk_smooth_status(lua_State *L) {
    char out[4096];
    out[0] = 0;
    int n = srow_done("walk_smooth_status", out, sizeof(out), accept_ui() ? wsm_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* The row at the cursor (or the oldest kept) and the next cursor; nil when there is none yet. */
static int lua_walk_smooth_row(lua_State *L) {
    char out[640];
    double cursor = p_lua_tonumber(L, 1);
    uint64_t next = 0;
    int n = accept_ui() && isfinite(cursor) && cursor >= 0 && floor(cursor) == cursor
                    ? wsm_row_text((uint64_t)cursor, out, sizeof(out), &next)
                    : 0;
    if (!n) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    p_lua_pushnumber(L, (double)next);
    return 2;
}
