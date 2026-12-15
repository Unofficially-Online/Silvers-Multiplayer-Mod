/* Load the launcher's table before the first step. */
static int lua_speech_language(lua_State *L) {
    const char *path = p_lua_tolstring(L, 1, NULL);
    p_lua_pushnumber(L, accept_ui() && slang_arm(path));
    return 1;
}
static int lua_speech_language_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("speech_language_status", out, sizeof(out),
                      accept_ui() ? slang_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
