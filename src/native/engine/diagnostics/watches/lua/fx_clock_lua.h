/* Fx clock, Lua surface: gate.fx_clock_arm(1) arms the diagnostic, gate.fx_clock_status() reads its row.
 * Turn on: native_gate_fx_clock = true, off by default. The probe arms it at its first row.
 * Module: diagnostics/watches/fx_clock.h. History: docs/native/history/fx_clock.md */

/* ---- Arming and status ---- */

static int lua_fx_clock_arm(lua_State *L) {
    fxc_arm(p_lua_tonumber(L, 1) != 0);
    p_lua_pushnumber(L, fxc_armed);
    return 1;
}
static int lua_fx_clock_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("fx_clock_status", out, sizeof(out), accept_ui() ? fxc_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
