/* load_steer(mode): 1 on, 2 observe: the steering behaviours a save builds draw from a keyed word (determinism/random/load_steer.h).
 * load_steer_status(), load_steer_row(i): the load's drawing calls. */
static int lua_load_steer(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && lstr_arm((int)mode));
    return 1;
}
static int lua_load_steer_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("load_steer_status", out, sizeof(out), accept_ui() ? lstr_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_load_steer_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < LSTR_ROWS && floor(index) == index) {
        n = lstr_row_text((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
