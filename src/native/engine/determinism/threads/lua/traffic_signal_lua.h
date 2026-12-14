/* Traffic signal (Lua): gate.traffic_signal and gate.traffic_signal_status.
 * Module: determinism/threads/traffic_signal.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/traffic_signal.md */

#ifndef X4MP_RUST_TRAFFIC_SIGNAL /* the C Lua methods; Rust: rust_lua.h */
/* traffic_signal(): native_gate_traffic_signal, before the first tick. */
static int lua_traffic_signal(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && tsig_arm());
    return 1;
}
static int lua_traffic_signal_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("traffic_signal_status", out, sizeof(out), tsig_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/threads/traffic_signal/rust_check.h"
#endif
#else
#include "determinism/threads/traffic_signal/rust_lua.h"
#endif
