/* Dock store (Lua): gate.dock_store and gate.dock_store_status (determinism/flight/dock_store.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread. core/gate.c includes this file
 * where these functions stood in the unit.
 * History: docs/native/history/dock_store.md */

#ifndef X4MP_RUST_DOCK_STORE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.dock_store(observe): before the snapshot load; 1 observes (counts, X4's answers). Answers 1 armed. */
static int lua_dock_store(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && dks_arm(p_lua_tonumber(L, 1) == 1));
    return 1;
}
/* gate.dock_store_status(): the DOCK_STORE row, or nil. */
static int lua_dock_store_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? dks_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/flight/dock_store/rust_check.h"
#endif
#else
#include "determinism/flight/dock_store/rust_lua.h"
#endif
