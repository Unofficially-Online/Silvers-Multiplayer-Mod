/* Pilot travel, Lua surface: gate.pilot_travel() and gate.pilot_travel_status()
 * (players/slots/pilot_travel.h). The probe arms the module before the snapshot load and writes its row
 * when the row changes.
 * Turn on: native_gate_pilot_travel = true (session default).
 * History: docs/native/history/pilot_travel.md */

#ifndef X4MP_RUST_PILOT_TRAVEL /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (tools/dev/native_gate_probe.lua, UI thread; 0 or nil on another thread).
 *   gate.pilot_travel()          arming, before the snapshot load and the first frame: 1 armed
 *   gate.pilot_travel_status()   every 60 ticks (a PILOT_TRAVEL row when it changed), for the watcher and at
 *                                the stop: the row */

/* ---- Arming and status ---- */

static int lua_pilot_travel(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && ptrv_arm());
    return 1;
}
static int lua_pilot_travel_status(lua_State *L) {
    char out[1024];
    int n = accept_ui() ? ptrv_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_travel/rust_check.h"
#endif
#else
#include "players/slots/pilot_travel/rust_lua.h"
#endif
