/* HUD boxes, part kept in C: the Lua API resolved by name from lua51_64.dll, whole or not at all (a test
 * puts its stand-ins in place first: then they stay). Included by the umbrella at this spot. */

static int hbox_lua_api(void) {
    HMODULE runtime = GetModuleHandleW(L"lua51_64.dll");
    if (hbox_lua.getupvalue) {
        return 1;
    }
    if (!runtime) {
        return 0;
    }
    __typeof__(hbox_lua) api;
#define HBOX_RESOLVE(field, name)                      \
    api.field = (void *)GetProcAddress(runtime, name); \
    if (!api.field)                                    \
    return 0
    HBOX_RESOLVE(getupvalue, "lua_getupvalue");
    HBOX_RESOLVE(setfield, "lua_setfield");
    HBOX_RESOLVE(ref, "luaL_ref");
    HBOX_RESOLVE(tonumber, "lua_tonumber");
    HBOX_RESOLVE(newuserdata, "lua_newuserdata");
    HBOX_RESOLVE(createtable, "lua_createtable");
    HBOX_RESOLVE(pushcclosure, "lua_pushcclosure");
    HBOX_RESOLVE(setmetatable, "lua_setmetatable");
    HBOX_RESOLVE(touserdata, "lua_touserdata");
    HBOX_RESOLVE(cpcall, "lua_cpcall");
#undef HBOX_RESOLVE
    hbox_lua = api;
    return 1;
}
