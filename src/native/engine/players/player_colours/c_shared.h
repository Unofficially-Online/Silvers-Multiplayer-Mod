/* Player colours, part: the Lua API table (hud_boxes and the tests write it) and the near page (the tests
 * set, read and free it): C-owned while the rest is in Rust. Included by the umbrella at this spot. */

/* The Lua API of X4's runtime (lua51_64.dll), for the target system's state. */
static struct {
    int (*gettop)(lua_State *);
    void (*settop)(lua_State *, int);
    int (*getstack)(lua_State *, int, pcol_debug *);
    int (*getinfo)(lua_State *, const char *, pcol_debug *);
    void (*getfenv)(lua_State *, int);
    int (*setfenv)(lua_State *, int);
    void (*getfield)(lua_State *, int, const char *);
    int (*type)(lua_State *, int);
    void (*pushvalue)(lua_State *, int);
    void (*rawgeti)(lua_State *, int, int);
    int (*loadbuffer)(lua_State *, const char *, size_t, const char *);
    int (*pcall)(lua_State *, int, int, int);
    const char *(*tolstring)(lua_State *, int, size_t *);
} pcol_lua;

/* ---- State ---- */

static unsigned char *pcol_page;
