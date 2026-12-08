/* Gate sweep (Lua): gate.gate_sweep and gate.gate_sweep_status (determinism/navigation/gate_sweep.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread. core/gate.c includes this file
 * where these functions stood in the unit.
 * History: docs/native/history/gate_sweep.md */

/* ---- Arming and status ---- */

/* gate.gate_sweep(): before the snapshot load; 1 armed. */
static int lua_gate_sweep(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && gsw_arm());
    return 1;
}
/* gate.gate_sweep_status(): the GATE_SWEEP row, or nil. */
static int lua_gate_sweep_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? gsw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
