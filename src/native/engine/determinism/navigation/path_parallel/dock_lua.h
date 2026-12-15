static int lua_dock_path_group(lua_State *L) {
    const double mode = p_lua_tonumber(L, 1), from = p_lua_tonumber(L, 2), to = p_lua_tonumber(L, 3);
    int ok = accept_ui() && (mode == 0.0 || mode == 1.0 || mode == 2.0) && isfinite(from) && isfinite(to) &&
             from >= 0 && to >= 0 && from <= 1e12 && to <= 1e12 && floor(from) == from && floor(to) == to &&
             (mode == 0.0 || pdock_pins());
    p_lua_pushnumber(L, ok && pdock_arm((int)mode, (uint64_t)from, (uint64_t)to));
    return 1;
}
static int lua_dock_path_group_row(lua_State *L) {
    char out[400];
    int n = accept_ui() ? pdock_row_next(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
