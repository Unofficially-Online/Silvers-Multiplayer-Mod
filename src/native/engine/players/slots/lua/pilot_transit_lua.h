/* Pilot transit, Lua surface: gate.pilot_present_transit(on).
 * Arms the cockpit gate effect for players 2..N (pilot_transit.h); 1 = on, which checks X4's code on slot
 * 2..N. Called by the probe before gate.pilot_present; an identical rerun after a UI reload succeeds.
 * Turn on: native_gate_pilot_present_transit = true (session default).
 * History: docs/native/history/pilot_transit.md */

#ifndef X4MP_RUST_PILOT_TRANSIT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Lua call ---- */

static int lua_pilot_present_transit(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = ptran_asked == (int)on; /* an identical rerun after a UI reload */
    } else if (ok) {
        if (on == 1.0 && stats.slot >= 2) {
            ok = ptran_pins();
        }
        if (ok) {
            ptran_reset();
        }
    } /* the first arming: counters from 0 */
    if (ok) {
        ptran_asked = (int)on;
        ptran_on = (int)on && stats.slot >= 2;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_transit/rust_check.h"
#endif
#else
#include "players/slots/pilot_transit/rust_lua.h"
#endif
