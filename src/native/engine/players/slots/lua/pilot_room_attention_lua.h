/* Pilot room attention, Lua surface: gate.pilot_slots_room_attention(on, first)
 * (players/slots/pilot_room_attention.h). The probe arms it in its config block, before the first tick.
 * Turn on: native_gate_pilot_slots_room_attention (on in every session).
 * History: docs/native/history/pilot_room_attention.md */

#ifndef X4MP_RUST_PILOT_ROOM_ATTENTION /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* On a UI reload, only accept the original player attention switch. */
static int lua_pilot_slots_player_attention(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    const int ok = (on == 0.0 || on == 1.0) && (!stats.issued || ppat_on == (int)on);
    if (ok) {
        ppat_on = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* Arm room hooks and optionally include player one. On reload the two switches must match.
 * Validate the pins on the live image before arming. */
static int lua_pilot_slots_room_attention(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const double first = p_lua_tonumber(L, 2);
    const int valid = (on == 0.0 || on == 1.0) && (first == 0.0 || (first == 1.0 && on == 1.0));
    const char *why = "-";
    char pins[32];
    unsigned failed_rva = 0;
    int ok = valid && (!stats.issued || (prat_on == (int)on && prat_first == (int)first));
    if (!ok) {
        why = valid ? "rerun" : "value";
    } else if (on == 1.0 && !prat_arm_check(image, &failed_rva)) {
        snprintf(pins, sizeof(pins), "pins:%x", failed_rva);
        why = pins;
        ok = 0;
    }
    if (ok) {
        prat_on = (int)on;
        prat_first = (int)first;
    }
    p_lua_pushnumber(L, ok);
    p_lua_pushlstring(L, why, strlen(why));
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_room_attention/rust_check.h"
#endif
#else
#include "players/slots/pilot_room_attention/rust_lua.h"
#endif
