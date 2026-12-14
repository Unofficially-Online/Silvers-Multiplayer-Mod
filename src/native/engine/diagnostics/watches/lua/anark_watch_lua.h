/* Anark watch, Lua surface: gate.anark_watch(1) arms it, gate.anark_watch_status() reads the ANARK_WATCH row.
 * Turn on: native_gate_anark_watch = true, off by default.
 * Module: diagnostics/watches/anark_watch.h. History: docs/native/history/anark_watch.md */

/* ---- Arming and status ---- */

static int lua_anark_watch(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && ankw_arm());
    return 1;
}
static int lua_anark_watch_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("anark_watch_status", out, sizeof(out), ankw_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
