/* Pilot room attention, Lua surface: gate.pilot_slots_room_attention(on)
 * (players/slots/pilot_room_attention.h). The probe arms it in its config block, before the first tick.
 * Turn on: native_gate_pilot_slots_room_attention (on in every session).
 * History: docs/native/history/pilot_room_attention.md */

#ifndef X4MP_RUST_PILOT_ROOM_ATTENTION /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.pilot_slots_room_attention(on) (native_gate_pilot_slots_room_attention): a seated slot 2..N's player's
 * room is inroom, as X4's own player's; its hooks go in with the slots' hooks at the seat. Every client, in
 * the probe's config block, before the first tick; a reloaded UI asking again gets the same answer. On: the
 * pins are checked on the live image here. Answers 1 or 0, and what refused ("-", "pins:<rva>", "rerun"). */
static int lua_pilot_slots_room_attention(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int valid = on == 0.0 || on == 1.0;
    const char *why = "-";
    char pins[32];
    unsigned failed_rva = 0;
    int ok = valid && (!stats.issued || prat_on == (int)on);
    if (!ok) {
        why = valid ? "rerun" : "value";
    } else if (on == 1.0 && !prat_arm_check(image, &failed_rva)) {
        snprintf(pins, sizeof(pins), "pins:%x", failed_rva);
        why = pins;
        ok = 0;
    }
    if (ok) {
        prat_on = (int)on;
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
