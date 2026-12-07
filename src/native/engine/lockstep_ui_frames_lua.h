/* gate.ui_frames(mode), gate.ui_frames_status(), gate.ui_frames_extra() (lockstep_ui_frames.h).
 * mode 1 on, 2 'observe' (the measurement only), 0 off; before the start, after gate.render_frames. */
static int lua_ui_frames(lua_State *L) {p_lua_pushnumber(L,uif_configure((int)p_lua_tonumber(L,1),used));return 1;}
static int lua_ui_frames_status(lua_State *L) {
    char out[1280];out[0]=0;int n=srow_done("ui_frames_status",out,sizeof(out),accept_ui()?uif_status(out,sizeof(out)):0);
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
/* 1 inside an extra frame's UI pass: the probe's onUpdate does presentation only (its per-step frame waits for the step). */
static int lua_ui_frames_extra(lua_State *L) {p_lua_pushnumber(L,InterlockedCompareExchange(&uif_extra,0,0)!=0);return 1;}
