/* View events (Lua): gate.view_events and gate.view_events_status.
 * Module: determinism/attention/view_events.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/view_events.md */

#ifndef X4MP_RUST_VIEW_EVENTS /* the C Lua methods; Rust: rust_lua.h */
/* view_events(1): from the probe, before the first tick. */
static int lua_view_events(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && on == 1 && vev_arm());
    return 1;
}
static int lua_view_events_status(lua_State *L) {
    char out[192];
    out[0] = 0;
    int n = srow_done("view_events_status", out, sizeof(out), accept_ui() ? vev_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/view_events/rust_check.h"
#endif
#else
#include "determinism/attention/view_events/rust_lua.h"
#endif
