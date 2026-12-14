/* Pilot helm, Lua surface: gate.pilot_helm() (players/slots/pilot_helm.h). The probe arms it after
 * gate.pilot_foot_slots, before the first tick.
 * Turn on: native_gate_pilot_helm = true (session default).
 * History: docs/native/history/pilot_helm.md */

#ifndef X4MP_RUST_PILOT_HELM /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.pilot_helm(): the ship's NPC pilot leaves the seat a slot 2..N takes and comes back at its stand-up,
 * X4's own signals (players/slots/pilot_helm.h). After gate.pilot_foot_slots, before the first tick. 1, or 0
 * and the reason. */
static int lua_pilot_helm(lua_State *L) {
    pstk_arm_refuse("thread");
    int ok = accept_ui() && phelm_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_helm/rust_check.h"
#endif
#else
#include "players/slots/pilot_helm/rust_lua.h"
#endif
