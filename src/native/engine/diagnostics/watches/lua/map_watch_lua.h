/* Map watch, Lua surface: gate.map_watch_arm(on) arms it, gate.map_watch() reads this step's MAP_WATCH row.
 * Turn on: native_gate_map_watch = true, off by default. The probe arms it at its first row.
 * Module: diagnostics/watches/map_watch.h. History: docs/native/history/map_watch.md */

/* ---- Arming and the row ---- */

static int lua_map_watch_arm(lua_State *L) {
    mwatch_armed = p_lua_tonumber(L, 1) != 0;
    p_lua_pushnumber(L, mwatch_armed);
    return 1;
}
static int lua_map_watch(lua_State *L) {
    char out[1536];
    int n = accept_ui() ? mwatch_row(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
