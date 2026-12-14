/* Fit rows, Lua surface: gate.fit_rows(first, last) arms the window, gate.fit_row(i) reads row i,
 * gate.fit_status() the status row.
 * Turn on: native_gate_fit_rows = {first tick, last tick} (diagnostic, off).
 * Module: diagnostics/traces/fit_rows.h. History: docs/native/history/fit_rows.md */

/* ---- Arming ---- */

static int lua_fit_rows(lua_State *L) {
    const double first = p_lua_tonumber(L, 1), last = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, accept_ui() && isfinite(first) && isfinite(last) && first >= 1 && last >= first &&
                                floor(first) == first && floor(last) == last &&
                                fitw_arm((uint64_t)first, (uint64_t)last));
    return 1;
}

/* ---- Rows and status ---- */

static int lua_fit_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    static char out[FIT_ARGS * (4 * FIT_BYTES + 8) + 96];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && floor(index) == index) {
        n = fit_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_fit_status(lua_State *L) {
    char out[256];
    const int n = accept_ui() ? fitw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
