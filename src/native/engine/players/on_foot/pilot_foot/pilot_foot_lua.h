/* Foot, Lua surface: gate.pilot_foot() (players/on_foot/pilot_foot.h). The probe arms it after
 * gate.pilot_stock, before the first tick, on every client.
 * Turn on: native_gate_pilot_foot (on by default).
 * History: docs/native/history/pilot_foot.md */

#ifndef X4MP_RUST_PILOT_FOOT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.pilot_foot(): slot 1 gets up and walks through the stock record on every client
 * (players/on_foot/pilot_foot.h); the docked menu's GetUp is claimed in the UI guard. After gate.pilot_stock,
 * before the first tick, on every client. 1, or 0 and the reason. */
static int lua_pilot_foot(lua_State *L) {
    pstk_arm_refuse("thread");
    int ok = accept_ui() && pfoot_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/on_foot/pilot_foot/rust_check.h"
#endif
#else
#include "players/on_foot/pilot_foot/rust_lua.h"
#endif
