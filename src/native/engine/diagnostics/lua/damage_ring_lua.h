/* gate.damage_ring(path): native_gate_damage_ring, diagnostics/damage_ring.h;
 * gate.damage_ring_status(); gate.damage_ring_dump() (the rings into the arm's file: a summary row,
 * or nil and why). */
static int lua_damage_ring(lua_State *L) {
    size_t n = 0;
    const char *path = p_lua_tolstring(L, 1, &n);
    p_lua_pushnumber(L, accept_ui() && path && dring_arm(path));
    return 1;
}
static int lua_damage_ring_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("damage_ring_status", out, sizeof(out), dring_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_damage_ring_dump(lua_State *L) {
    char out[256];
    out[0] = 0;
    const int ok = accept_ui() && dring_dump(out, sizeof(out));
    if (ok) {
        p_lua_pushlstring(L, out, strlen(out));
        return 1;
    }
    p_lua_pushnil(L);
    p_lua_pushlstring(L, out, strlen(out));
    return 2;
}
