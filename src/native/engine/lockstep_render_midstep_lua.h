/* gate.render_midstep(on), gate.render_midstep_status(), gate.render_present_status() (lockstep_render_midstep.h),
 * gate.render_pace_status() (lockstep_render_display.h). */
static int lua_render_midstep(lua_State *L) {p_lua_pushnumber(L,rmid_configure((int)p_lua_tonumber(L,1),used));return 1;}
static int lua_render_midstep_status(lua_State *L) {
    char out[2048];out[0]=0;int n=srow_done("render_midstep_status",out,sizeof(out),accept_ui()?rmid_status(out,sizeof(out)):0);
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
static int lua_render_present_status(lua_State *L) {
    char out[640];out[0]=0;int n=srow_done("render_present_status",out,sizeof(out),accept_ui()?rmid_present_status(out,sizeof(out)):0);
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
static int lua_render_pace_status(lua_State *L) {
    char out[1024];out[0]=0;int n=srow_done("render_pace_status",out,sizeof(out),accept_ui()?rpace_status(out,sizeof(out)):0);
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
