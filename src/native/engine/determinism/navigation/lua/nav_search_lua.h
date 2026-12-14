/* Nav search (Lua): gate.nav_search, gate.nav_search_watch and gate.nav_search_status
 * (determinism/navigation/nav_search.h). The probe (tools/dev/native_gate_probe.lua) calls them on the UI
 * thread, on every client, before the first admitted frame. core/gate.c includes this file where these
 * functions stood in the unit.
 * History: docs/native/history/nav_search.md */

#ifndef X4MP_RUST_NAV_SEARCH /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.nav_search(mode, rate): 'steps' stops a search after a count of its steps (rate: steps a second of its
 * limit; absent: 0, the built-in rate), 'observe' keeps X4's clock and counts. */
static int lua_nav_search(lua_State *L) {
    size_t n = 0;
    const char *mode = p_lua_tolstring(L, 1, &n);
    p_lua_pushnumber(L, navs_arm(n ? mode : NULL, p_lua_tonumber(L, 2)));
    return 1;
}
/* gate.nav_search_watch(from, to): one NAV_SEARCH row per search in ticks from..to (diagnostic; after it). */
static int lua_nav_search_watch(lua_State *L) {
    const int ok = navs_watch_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2));
    if (ok) {
        navs_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status ---- */

/* gate.nav_search_status(): the NAV_SEARCH status row, or nil. */
static int lua_nav_search_status(lua_State *L) {
    char out[600];
    int n = accept_ui() ? navs_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/nav_search/rust_check.h"
#endif
#else
#include "determinism/navigation/nav_search/rust_lua.h"
#endif
