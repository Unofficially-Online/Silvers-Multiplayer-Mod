/* The Lua ABI and the one set of runtime functions used by every method. */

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
