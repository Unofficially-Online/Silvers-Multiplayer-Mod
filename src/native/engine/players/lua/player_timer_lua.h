/* Player timer, Lua surface: gate.player_timer() and gate.player_timer_status() (players/player_timer.h).
 * The probe arms the module before the first admitted frame and reads its row every tick and at the stop.
 * Turn on: native_gate_player_timer = true (session default).
 * History: docs/native/history/player_timer.md */

#ifndef X4MP_RUST_PLAYER_TIMER /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (tools/dev/native_gate_probe.lua, UI thread).
 *   gate.player_timer()          arming, with the snapshot, before the first admitted frame: 1 armed
 *   gate.player_timer_status()   every tick (PLAYER_TIMER) and at the stop: the row, or nil */

/* ---- Arming and status ---- */

static int lua_player_timer(lua_State *L) {
    p_lua_pushnumber(L, pt_arm());
    return 1;
}
static int lua_player_timer_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("player_timer_status", out, sizeof(out), accept_ui() ? pt_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/player_timer/rust_check.h"
#endif
#else
#include "players/player_timer/rust_lua.h"
#endif
