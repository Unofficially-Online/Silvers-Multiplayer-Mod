/* Turret assist, Lua surface: gate.turret_assist() and gate.turret_assist_status()
 * (players/slots/turret_assist.h). The probe arms the module before the snapshot load; the watcher reads
 * its row, and the probe writes it at the stop.
 * Turn on: native_gate_turret_assist = true (session default).
 * History: docs/native/history/turret_assist.md */

#ifndef X4MP_RUST_TURRET_ASSIST /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (tools/dev/native_gate_probe.lua, UI thread; 0 or nil on another thread).
 *   gate.turret_assist()          arming, before the snapshot load and the first frame: 1 armed
 *   gate.turret_assist_status()   for the watcher every 600 ticks and at the stop: the TURRET_ASSIST row */

/* ---- Arming and status ---- */

static int lua_turret_assist(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && tast_arm());
    return 1;
}
static int lua_turret_assist_status(lua_State *L) {
    char out[320];
    int n = accept_ui() ? tast_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/turret_assist/rust_check.h"
#endif
#else
#include "players/slots/turret_assist/rust_lua.h"
#endif
