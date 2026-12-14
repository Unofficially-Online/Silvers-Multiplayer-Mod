/* Own throttle, part: the hook's own state (GetPlayerSpeed's entry, the page, X4's Lua API), kept in C with
 * the hook (c_kept.h) while the rest is in Rust. Included by sites.h at this spot. */

static const unsigned char othr_speed_bytes[OTHR_SPEED_PROLOGUE] = {0x40, 0x53, 0x55, 0x56, 0x41, 0x57};
static unsigned char *othr_page, othr_patched[5];
static int othr_hooked, othr_hook_restored = 1;
static int (*othr_speed_original)(lua_State *);
static int (*othr_lua_gettop)(lua_State *);
static int (*othr_lua_toboolean)(lua_State *, int);
static void (*othr_lua_replace)(lua_State *, int);
static void (*othr_lua_pushboolean)(lua_State *, int);
/* The hook's counters: UI thread. */
static uint64_t othr_hook_calls, othr_hook_short, othr_hook_thread;
