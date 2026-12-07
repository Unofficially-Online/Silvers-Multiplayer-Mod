/* Lua surface of the default-off own-ship solver observation (lockstep_own_solver.h).
 * gate.own_solver('observe' | 'present' | 'both'): after gate.own_predict; 1, or 0 and why (an identical rerun after a loading-UI reload succeeds).
 * gate.own_solver_frame(tick): this step's row (UI thread, slot 6, after gate.own_predict_frame), or nil.
 * gate.own_solver_delta(tick), gate.own_solver_dump(part 0..49): what an offline replay needs, or nil.
 * gate.own_solver_draw(0 | 1 | -1): this client's drawing with it or with the predictor's own models, in the running game (asked
 *   with -1: as it is). 1 with it, 0 without; nil when it isn't armed to draw.
 * gate.own_solver_near(N): after it, the ships X4 flies too (lockstep_near_solver.h), in this row; 1, or 0 and why.
 * gate.own_solver_status(). */
static int lua_own_solver_draw(lua_State *L) {
    const double on=p_lua_tonumber(L,1);
    if(!osolv_armed || !osolv_draws || osolv_failed) {p_lua_pushnil(L);return 1;}
    if(on==0 || on==1) osolv_off=on==0;
    p_lua_pushnumber(L,!osolv_off);return 1;
}
static int lua_own_solver(lua_State *L) {
    size_t length=0;const char *mode=p_lua_tolstring(L,1,&length);
    const int both=mode && !strcmp(mode,"both"),draws=both || (mode && !strcmp(mode,"present")),checks=both || (mode && !strcmp(mode,"observe"));
    const int ok=accept_ui() && osolv_arm(draws,checks);
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    p_lua_pushlstring(L,osolv_stage,strlen(osolv_stage));return 2;
}
static int osolv_lua_whole(double v,double limit) {return isfinite(v) && floor(v)==v && v>=0 && v<limit;}
static int lua_own_solver_frame(lua_State *L) {
    const double tick=p_lua_tonumber(L,1);char out[7168];int n=0;
    if(accept_ui() && stats.active && boot_phase==3 && osolv_lua_whole(tick,9007199254740992.0)) n=osolv_frame((uint64_t)tick,out,2048u);
    if(n>0) {const int m=nsolv_frame((uint64_t)tick,out+n,sizeof(out)-(size_t)n);if(m>0) n+=m;}
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);
    return 1;
}
static int lua_own_solver_delta(lua_State *L) {
    static char out[OSOLV_DELTAS*24u+256u];const double tick=p_lua_tonumber(L,1);
    const int n=accept_ui() && osolv_lua_whole(tick,9007199254740992.0)?osolv_delta_text((uint64_t)tick,out,sizeof(out)):0;
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);
    return 1;
}
static int lua_own_solver_dump(lua_State *L) {
    static char out[OSOLV_PART*2u+256u];const double part=p_lua_tonumber(L,1);
    const int n=accept_ui() && osolv_lua_whole(part,64.0)?osolv_dump_text((unsigned)part,out,sizeof(out)):0;
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);
    return 1;
}
static int lua_own_solver_near(lua_State *L) {
    const double count=p_lua_tonumber(L,1);
    const int ok=accept_ui() && osolv_lua_whole(count,NSOLV_SHIPS+1.0) && nsolv_arm((unsigned)count);
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    p_lua_pushlstring(L,nsolv_stage,strlen(nsolv_stage));return 2;
}
static int lua_own_solver_status(lua_State *L) {
    char out[4096];out[0]=0;int n=accept_ui()?osolv_status(out,3584u):0;
    if(n>0 && nsolv_installed) n+=nsolv_status(out+n,sizeof(out)-(size_t)n);
    n=srow_done("own_solver_status",out,sizeof(out),n);
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);
    return 1;
}
