/* The test owns the trace. Each stub records calls through the state the gate passes to Lua. */
typedef struct lua_State lua_State;
typedef int (*lua_CFunction)(lua_State *);

typedef struct {
    const char *function;
    int first, second;
    lua_CFunction callback;
    const char *field;
} LuaOpenCall;

struct lua_State {
    LuaOpenCall *calls;
    size_t capacity, count;
};
