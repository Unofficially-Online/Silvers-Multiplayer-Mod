/* HUD boxes, part: the Lua API table of X4's runtime (lua51_64.dll) the module calls; the tests put their
 * stand-ins in. C-owned while the rest is in Rust. Included by the umbrella at this spot. */

static struct {
    const char *(*getupvalue)(lua_State *, int, int);
    void (*setfield)(lua_State *, int, const char *);
    int (*ref)(lua_State *, int);
    double (*tonumber)(lua_State *, int);
    void *(*newuserdata)(lua_State *, size_t);
    void (*createtable)(lua_State *, int, int);
    void (*pushcclosure)(lua_State *, int (*)(lua_State *), int);
    int (*setmetatable)(lua_State *, int);
    void *(*touserdata)(lua_State *, int);
    int (*cpcall)(lua_State *, int (*)(lua_State *), void *);
} hbox_lua;
