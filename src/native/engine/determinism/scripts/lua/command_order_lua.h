/* Command order, Lua functions: gate.command_order('observe' | 'sort') arms it and command_order_rows() its
 * rows, before the first tick; _status() and _row(index) read them.
 * Module: determinism/scripts/command_order.h. */

/* ---- Turn on ---- */

static int lua_command_order(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 7 && !memcmp(mode, "observe", 7) ? CO_OBSERVE
            : mode && length == 4 && !memcmp(mode, "sort", 4)  ? CO_SORT
                                                               : CO_OFF;
    p_lua_pushnumber(L, m != CO_OFF && co_arm(m, path_options));
    return 1;
}
static int lua_command_order_rows(lua_State *L) {
    p_lua_pushnumber(L, co_trace_arm());
    return 1;
}

/* ---- Status and rows ---- */

static int lua_command_order_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("command_order_status", out, sizeof(out),
                      accept_ui() ? co_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_command_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = co_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
