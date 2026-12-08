/* Join specdrop, Lua surface: gate.join_specdrop(on) sets the switch, gate.join_specdrop_status() its row.
 * Turn on: native_gate_join_specdrop = true, off by default (diagnostic); meant for native_gate_join_pend.
 * Module: session/join/join_specdrop.h. History: docs/native/history/join_specdrop.md */

/* ---- Switch and status ---- */

static int lua_join_specdrop(lua_State *L) {
    join_specdrop_on = p_lua_tonumber(L, 1) != 0.0;
    p_lua_pushnumber(L, 1);
    return 1;
}
static int lua_join_specdrop_status(lua_State *L) {
    char out[96];
    int n = join_specdrop_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
