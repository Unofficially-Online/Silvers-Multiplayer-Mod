/* Player colours, part kept in C: the Lua API resolved by name from lua51_64.dll (GetModuleHandleW and
 * GetProcAddress have no x4::os form yet: CORE-REQUESTS.md). Included by the umbrella at this spot. */

/* Resolved whole or not at all (a test puts its stand-ins in place first: then they stay). */
static int pcol_lua_api(void) {
    HMODULE runtime = GetModuleHandleW(L"lua51_64.dll");
    if (pcol_lua.gettop) {
        return 1;
    }
    if (!runtime) {
        return 0;
    }
    __typeof__(pcol_lua) api;
#define PCOL_RESOLVE(field, name)                      \
    api.field = (void *)GetProcAddress(runtime, name); \
    if (!api.field)                                    \
    return 0
    PCOL_RESOLVE(gettop, "lua_gettop");
    PCOL_RESOLVE(settop, "lua_settop");
    PCOL_RESOLVE(getstack, "lua_getstack");
    PCOL_RESOLVE(getinfo, "lua_getinfo");
    PCOL_RESOLVE(getfenv, "lua_getfenv");
    PCOL_RESOLVE(setfenv, "lua_setfenv");
    PCOL_RESOLVE(getfield, "lua_getfield");
    PCOL_RESOLVE(type, "lua_type");
    PCOL_RESOLVE(pushvalue, "lua_pushvalue");
    PCOL_RESOLVE(rawgeti, "lua_rawgeti");
    PCOL_RESOLVE(loadbuffer, "luaL_loadbuffer");
    PCOL_RESOLVE(pcall, "lua_pcall");
    PCOL_RESOLVE(tolstring, "lua_tolstring");
#undef PCOL_RESOLVE
    pcol_lua = api;
    return 1;
}
