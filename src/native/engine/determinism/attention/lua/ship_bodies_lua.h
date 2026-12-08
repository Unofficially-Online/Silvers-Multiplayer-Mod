/* Ship bodies (Lua): gate.ship_bodies and gate.ship_bodies_status.
 * Module: determinism/attention/ship_bodies.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/ship_bodies.md */

/* Before the snapshot load; 1 armed. */
static int lua_ship_bodies(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && sbody_arm());
    return 1;
}
static int lua_ship_bodies_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? sbody_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
