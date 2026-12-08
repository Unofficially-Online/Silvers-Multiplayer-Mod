/* Gate Lua ABI: the Lua 5.1 C functions the gate calls, resolved from X4's own Lua runtime.
 * X4 removes ffi.load, so the gate is a Lua 5.1 module, like the fixed-tick DLL before it.
 * Also holds gate.relay_host: the opt-in remote relay address, set before the gate starts.
 * Shared by the Windows and the Linux gate.
 * History: docs/native/history/gate_lua_abi.md */

/* Entry points.
 *   p_lua_*          every Lua method; filled once by luaopen_x4lan_gate (core/gate.c), by export name
 *   lua_relay_host   gate.relay_host("a.b.c.d"): the probe, before gate.start (later: the same one only) */

/* ---- Lua functions we call ---- */

typedef struct lua_State lua_State;
typedef int (*lua_CFunction)(lua_State *);
#define API(ret, name, args) static ret(*p_##name) args
API(double, lua_tonumber, (lua_State *, int));
API(const char *, lua_tolstring, (lua_State *, int, size_t *));
API(void, lua_pushnumber, (lua_State *, double));
API(void, lua_pushnil, (lua_State *));
API(void, lua_pushlstring, (lua_State *, const char *, size_t));
API(void, lua_createtable, (lua_State *, int, int));
API(void, lua_setfield, (lua_State *, int, const char *));
API(void, lua_pushcclosure, (lua_State *, lua_CFunction, int));
API(void, lua_rawseti, (lua_State *, int, int)); /* optional: protocol 3's s.inputs list needs it */
/* Optional: presentation/ui/menus/md_media.h reads the descriptor the UI's StartCutscene is given. */
static void *(*p_lua_touserdata)(lua_State *, int)__attribute__((unused));

/* ---- Relay address ---- */

/* Once started, only the same address returns 1: the probe repeats its configuration after a UI reload. */
static int lua_relay_host(lua_State *L) {
    uint32_t address;
    int ok = relay_host_parse(p_lua_tolstring(L, 1, NULL), &address);
    if (ok && used) {
        ok = address == relay_address;
    } else if (ok) {
        relay_address = address;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
