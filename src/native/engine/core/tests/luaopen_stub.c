/* Test-only lua51_64.dll. Even an unexpected Lua call must show up in the trace. */
#include <windows.h>
#include "luaopen_stub.h"

static void record(lua_State *L, LuaOpenCall call) {
    if (L->count < L->capacity) {
        L->calls[L->count] = call;
    }
    ++L->count;
}

#ifndef OMIT_TONUMBER
__declspec(dllexport) double lua_tonumber(lua_State *L, int index) {
    record(L, (LuaOpenCall){.function = __func__, .first = index});
    return 0;
}
#endif

#ifndef OMIT_TOLSTRING
__declspec(dllexport) const char *lua_tolstring(lua_State *L, int index, size_t *length) {
    (void)length;
    record(L, (LuaOpenCall){.function = __func__, .first = index});
    return NULL;
}
#endif

#ifndef OMIT_PUSHNUMBER
__declspec(dllexport) void lua_pushnumber(lua_State *L, double value) {
    (void)value;
    record(L, (LuaOpenCall){.function = __func__});
}
#endif

#ifndef OMIT_PUSHNIL
__declspec(dllexport) void lua_pushnil(lua_State *L) {
    record(L, (LuaOpenCall){.function = __func__});
}
#endif

#ifndef OMIT_PUSHLSTRING
__declspec(dllexport) void lua_pushlstring(lua_State *L, const char *value, size_t length) {
    (void)value;
    (void)length;
    record(L, (LuaOpenCall){.function = __func__});
}
#endif

#ifndef OMIT_CREATETABLE
__declspec(dllexport) void lua_createtable(lua_State *L, int array, int fields) {
    record(L, (LuaOpenCall){.function = __func__, .first = array, .second = fields});
}
#endif

#ifndef OMIT_SETFIELD
__declspec(dllexport) void lua_setfield(lua_State *L, int index, const char *field) {
    record(L, (LuaOpenCall){.function = __func__, .first = index, .field = field});
}
#endif

#ifndef OMIT_PUSHCCLOSURE
__declspec(dllexport) void lua_pushcclosure(lua_State *L, lua_CFunction callback, int upvalues) {
    record(L, (LuaOpenCall){.function = __func__, .first = upvalues, .callback = callback});
}
#endif

#ifndef OMIT_RAWSETI
__declspec(dllexport) void lua_rawseti(lua_State *L, int index, int key) {
    record(L, (LuaOpenCall){.function = __func__, .first = index, .second = key});
}
#endif

#ifndef OMIT_TOUSERDATA
__declspec(dllexport) LPVOID lua_touserdata(lua_State *L, int index) {
    record(L, (LuaOpenCall){.function = __func__, .first = index});
    return NULL;
}
#endif
