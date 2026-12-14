/* Travel snapshot (Lua): gate.travel_snapshot and gate.travel_snapshot_status
 * (determinism/navigation/travel_snapshot.h). The probe (tools/dev/native_gate_probe.lua) calls them on the
 * UI thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/travel_snapshot.md */

#ifndef X4MP_RUST_TRAVEL_SNAPSHOT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.travel_snapshot(): at boot; 1 armed. */
static int lua_travel_snapshot(lua_State *L) {
    p_lua_pushnumber(L, tsnap_arm());
    return 1;
}
/* gate.travel_snapshot_status(): the module's status row, or nil. */
static int lua_travel_snapshot_status(lua_State *L) {
    char out[2560];
    out[0] = 0;
    int n = srow_done("travel_snapshot_status", out, sizeof(out),
                      accept_ui() ? tsnap_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/travel_snapshot/rust_check.h"
#endif
#else
#include "determinism/navigation/travel_snapshot/rust_lua.h"
#endif
