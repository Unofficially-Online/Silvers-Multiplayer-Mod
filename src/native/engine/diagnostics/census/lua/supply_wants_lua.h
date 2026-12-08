/* Supply wants, Lua surface: gate.supply_wants(from, to) arms the window in ticks, gate.supply_wants_status()
 * reads the status row, gate.supply_wants_row(i) row i.
 * Turn on: native_gate_supply_wants = {from, to} in ticks, at most 600 (diagnostic, off by default).
 * Module: diagnostics/census/supply_wants.h. History: docs/native/history/supply_wants.md */

/* ---- Arming ---- */

static int lua_supply_wants(lua_State *L) {
    double from = p_lua_tonumber(L, 1), to = p_lua_tonumber(L, 2);
    int ok = isfinite(from) && isfinite(to) && from >= 1 && to >= from && to < 9007199254740992.0 &&
             floor(from) == from && floor(to) == to;
    p_lua_pushnumber(L, ok && sw_arm((uint64_t)from, (uint64_t)to));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_supply_wants_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? sw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_supply_wants_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = sw_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
