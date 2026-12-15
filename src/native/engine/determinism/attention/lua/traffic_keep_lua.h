/* gate.traffic_keep(mode): native_gate_traffic_keep (determinism/attention/traffic_keep.h), 1
 * 'observe', 2 true; after the traffic rows group, before the first tick. gate.traffic_keep_status():
 * the TRAFFIC_KEEP row. */
static int lua_traffic_keep(lua_State *L) {
    const double m = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (m == TK_OBSERVE || m == TK_ON) && tk_arm((int)m));
    return 1;
}
static int lua_traffic_keep_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = srow_done("traffic_keep_status", out, sizeof(out), tk_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
