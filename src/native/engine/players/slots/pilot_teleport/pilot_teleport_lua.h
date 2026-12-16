/* Pilot teleport, Lua surface: gate.pilot_teleport(entry) and gate.pilot_teleport_frame()
 * (players/slots/pilot_teleport.h). The probe arms it before the first tick and takes its rows.
 * Turn on: native_gate_pilot_teleport = true (default).
 * History: docs/native/history/pilot_teleport.md */

#ifndef X4MP_RUST_PILOT_TELEPORT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and rows ---- */

/* gate.pilot_teleport(entry): X4's move of a slot 2..N player on foot runs in that slot's scope as for X4's
 * own player, and a P_k that X4 connected stops the session safely (players/slots/pilot_teleport.h). entry
 * 1: native_gate_teleport_room_entry, 0 the earlier path. After gate.pilot_foot_slots and
 * gate.pilot_foot_bodies, before the first tick. 1, or 0 and the reason. */
static int lua_pilot_teleport(lua_State *L) {
    pstk_arm_refuse("thread");
    const double entry = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (entry == 0 || entry == 1) && ptele_arm(entry == 1);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
    return 2;
}
/* gate.pilot_teleport_frame(): the PILOT_TELEPORT rows since the last call, nil if none. */
static int lua_pilot_teleport_frame(lua_State *L) {
    const int ok = accept_ui();
    const char *text = ok ? ptele_take_rows() : NULL;
    if (text) {
        p_lua_pushlstring(L, text, strlen(text));
    } else {
        p_lua_pushnil(L);
    }
    p_lua_pushnumber(L, ok && ptele_take_arrival());
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_teleport/rust_check.h"
#endif
#else
#include "players/slots/pilot_teleport/rust_lua.h"
#endif
