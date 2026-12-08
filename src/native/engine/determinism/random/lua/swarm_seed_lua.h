/* Swarm seed (Lua): gate.swarm_seed(1) and gate.swarm_seed_status() (determinism/random/swarm_seed.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/swarm_seed.md */

/* ---- Arming and status ---- */

static int lua_swarm_seed(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && swseed_arm());
    return 1;
}
static int lua_swarm_seed_status(lua_State *L) {
    char out[96];
    out[0] = 0;
    int n = srow_done("swarm_seed_status", out, sizeof(out), swseed_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
