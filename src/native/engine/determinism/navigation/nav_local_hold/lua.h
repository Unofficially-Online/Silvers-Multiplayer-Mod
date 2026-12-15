/* ---- The local hold ---- */

/* nav_local_hold(1): a refresh asked by this client's own view does not run (NAV_LOCAL_HOLD), nor a local
 * preview of the Linear step (the preview hold; off only with X4LS_PREVIEW_HOLD=0).
 * nav_local_hold_rows(): its rows since the last call, with the stack of each new reader, one a line, for
 * the probe's log; nil when there are none. */
static int lua_nav_local_hold(lua_State *L) {
    char value[8];
    const int enabled =
            GetEnvironmentVariableA("X4LS_PREVIEW_HOLD", value, sizeof(value)) != 1 || value[0] != '0';
    int ok = p_lua_tonumber(L, 1) == 1.0 && nlh_arm();
    if (ok && !nlh_step_arm(enabled)) {
        nlh_stage = "step";
        ok = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_nav_local_hold_rows(lua_State *L) {
    static char out[sizeof(nlh_text)];
    const size_t n = accept_ui() ? nlh_take_rows(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_nav_local_hold_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("nav_local_hold_status", out, sizeof(out),
                      accept_ui() ? nlh_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
