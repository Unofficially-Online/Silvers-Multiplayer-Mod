/* HUD zone, Lua surface: gate.pilot_present_hud_zone(on) arms the module (players/camera/pilot_hud_zone.h).
 * The probe calls it before gate.pilot_present. It answers 1 when set; on also needs the pins to hold.
 * The scanners' event handlers become ours on every client; the per-frame rescan runs only on clients 2..N.
 * An identical rerun after a UI reload answers the same without arming again.
 * Turn on: native_gate_pilot_present_hud_zone (on by default).
 * History: docs/native/history/pilot_hud_zone.md */

#ifndef X4MP_RUST_PILOT_HUD_ZONE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_pilot_present_hud_zone(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = phz_asked == (int)on; /* an identical rerun after a UI reload */
    } else if (ok) { /* the first arming: counters from 0 */
        if (on == 1.0) {
            ok = phz_pins() && phz_events_install();
        } else {
            phz_events_uninstall();
        }
        if (ok) {
            phz_reset();
            phr_reset();
            phr_on = on == 1.0 && phr_pins();
        }
    }
    if (ok) {
        phz_asked = (int)on;
        phz_on = (int)on && stats.slot >= 2;
        if (!phz_on) {
            phr_on = 0;
        }
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/camera/pilot_hud_zone/rust_check.h"
#endif
#else
#include "players/camera/pilot_hud_zone/rust_lua.h"
#endif
