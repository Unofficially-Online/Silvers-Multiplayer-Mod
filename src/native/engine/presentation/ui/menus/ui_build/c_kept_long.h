#ifdef X4MP_RUST_UI_BUILD
/* The short-only implementation refuses long transfers at arming, before any part is sent. */
static int lua_ui_build_long(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && p_lua_tonumber(L, 1) == 0);
    return 1;
}
static int lua_ui_build_sweep(lua_State *L) {
    p_lua_pushnumber(L, 0);
    return 1;
}
static int lua_ui_build_sent(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
static int lua_ui_build_transfer(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
#endif
