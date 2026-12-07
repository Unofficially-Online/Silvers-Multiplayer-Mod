/* Lua surface of the dynamic step rate (lockstep_tick_rate.h; Windows gate). */
/* gate.tick_dynamic(min, max): after gate.tick_rate, before gate.start/gate.boot; once started only the same values return 1
 * (UI reloads). Not with peer links or wire crypto (the relay refuses them too). */
static int lua_tick_dynamic(lua_State *L) {
    const double lo=p_lua_tonumber(L,1),hi=p_lua_tonumber(L,2);
    int ok=isfinite(lo) && isfinite(hi) && !peer_on() && !wcg.armed && trate_configure(lo,hi,used);
    if(ok) trate_write_dt=trate_dt_write;
    p_lua_pushnumber(L,ok);return 1;
}
/* gate.tick_test_load(ms, from, to): test only (native_gate_tick_test_load), before the start. */
static int lua_tick_test_load(lua_State *L) {
    p_lua_pushnumber(L,trate_armed && trate_test_configure(p_lua_tonumber(L,1),p_lua_tonumber(L,2),p_lua_tonumber(L,3),used));return 1;
}
static int lua_tick_dynamic_status(lua_State *L) {
    char out[512];int n=trate_status(out,sizeof(out));
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);
    return 1;
}
/* gate.tick_now() -> the current step rate, the switches so far, the newest entry's epoch, the session clock in millionths
 * of a start-rate step (cheap: every tick; the same on every client at a step). */
static int lua_tick_now(lua_State *L) {
    p_lua_pushnumber(L,gate_tick_hz);p_lua_pushnumber(L,(double)trate_switches);p_lua_pushnumber(L,(double)trate_epoch);
    p_lua_pushnumber(L,(double)trate_units);return 4;
}
