/* Ship open, Lua surface: gate.ship_sound_open(on) (presentation/ui/ship_open.h). The probe arms it with
 * the presentation's sound parts, before the first tick.
 * Turn on: native_gate_ship_sound_open (on in every session; needs native_gate_pilot_present).
 * History: docs/native/history/ship_open.md */

#ifndef X4MP_RUST_SHIP_OPEN /* the C Lua methods; Rust: rust_lua.h */
/* ---- The open ship's sound ---- */

/* gate.ship_sound_open(on) (native_gate_ship_sound_open): the ship a player 2..N sits in is open to its pilot
 * for the sound's occlusion, on every client. Installs at once with on; 1 = set (on: the pins hold and the
 * six entries are X4's). */
static int lua_ship_sound_open(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && sopen_installed) {
        ok = on == 1.0; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0) {
        ok = sopen_pins() && sopen_install();
    }
    if (ok) {
        sopen_on = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/ship_open/rust_check.h"
#endif
#else
#include "presentation/ui/ship_open/rust_lua.h"
#endif
