/* Build rows, Lua surface: gate.build_rows() arms them, gate.build_rows_status() reads the status row,
 * gate.build_rows_row(i) row i.
 * Turn on: native_gate_build_rows = true (diagnostic, off by default).
 * Module: diagnostics/census/build_rows.h. History: docs/native/history/build_rows.md */

/* ---- Arming ---- */

static int lua_build_rows(lua_State *L) {
    p_lua_pushnumber(L, br_arm());
    return 1;
}

/* ---- Status and rows ---- */

static int lua_build_rows_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? br_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_build_rows_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[2048];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = br_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
