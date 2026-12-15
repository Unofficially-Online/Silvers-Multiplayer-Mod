/* The Lua switch and status row for native_gate_ui_codes. */
static int lua_ui_codes(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && uicode_arm());
    return 1;
}
static int lua_ui_codes_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("ui_codes_status", out, sizeof(out), uicode_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
