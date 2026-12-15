/* load_keys(mode): 1 on, 2 observe: every object a save loads draws from a word keyed for it (determinism/random/load_keys.h).
 * load_keys_status(), load_keys_row(i): the load's drawing scopes. */
static int lua_load_keys(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && lkey_arm((int)mode));
    return 1;
}
static int lua_load_keys_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = srow_done("load_keys_status", out, sizeof(out), accept_ui() ? lkey_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_load_keys_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < LKEY_ROWS && floor(index) == index) {
        n = lkey_row_text((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
