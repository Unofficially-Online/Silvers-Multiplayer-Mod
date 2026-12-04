/* Shared Lua helpers: gate.qpc_us, gate.sha256 (digest_hex per platform), gate.frame_timing, gate.tick_rate. */
/* gate.tick_rate(hz, pace): native_gate_tick_hz, before gate.boot (lockstep_tick.h). */
static int lua_tick_rate(lua_State *L) {
    p_lua_pushnumber(L,gate_tick_configure(p_lua_tonumber(L,1),p_lua_tonumber(L,2),used));return 1;
}
static int lua_qpc_us(lua_State *L) {
    LARGE_INTEGER now,f;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&f);
    p_lua_pushnumber(L,f.QuadPart?(double)now.QuadPart*1e6/(double)f.QuadPart:0);return 1;
}
#if defined(_WIN32)   /* the Windows gate's builds (lockstep_builds.h); the Linux gate has one */
/* gate.x4_build(): the running X4 build (lockstep_builds.h): its X4 build number, its name, then the RVAs the gate asked
 * for that the build's table does not hold (count, first) and the addresses it could not map back (count, first). */
static int lua_x4_build(lua_State *L) {
    p_lua_pushnumber(L,x4_builds[x4_build].number);p_lua_pushlstring(L,x4_builds[x4_build].name,strlen(x4_builds[x4_build].name));
    p_lua_pushnumber(L,(double)x4_unmapped);p_lua_pushnumber(L,(double)x4_unmapped_first);
    p_lua_pushnumber(L,(double)x4_unmapped_back);p_lua_pushnumber(L,(double)x4_unmapped_back_first);return 6;
}
#endif
static int lua_sha256(lua_State *L) {
    size_t length=0;const char *data=p_lua_tolstring(L,1,&length);char out[65];
    if(data && digest_hex(data,length,out)) p_lua_pushlstring(L,out,64);else p_lua_pushnil(L);return 1;
}
static int lua_frame_timing(lua_State *L) {
    char out[1024];int n=accept_ui()?frame_timing_status(out,sizeof(out)):0;
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
