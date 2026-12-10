/* Pilot bomb, Lua surface: gate.pilot_bomb(), gate.pilot_bomb_status() and the test call
 * gate.pilot_bomb_script(on) (players/slots/pilot_bomb.h). The probe arms the module in a session with the
 * stock piloting and reads its row; the UI replay's scripts set the test pick.
 * Turn on: native_gate_pilot_bomb = true (session default; needs native_gate_pilot_fire).
 * History: docs/native/history/pilot_bomb.md */

#ifndef X4MP_RUST_PILOT_BOMB /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread; 0 or nil on another thread).
 *   gate.pilot_bomb()             the probe, with the stock piloting and pilot fire 'record': 1 armed
 *   gate.pilot_bomb_script(on)    test only, the UI replay's bomb_script: 1, this client's captures without a
 *                                 pick take its soft target as one; 0 back. 1 accepted
 *   gate.pilot_bomb_status()      the probe every 600 ticks (PILOT_BOMB_STATUS) and at the stop: the row */

/* ---- Arming and the test pick ---- */

static int lua_pilot_bomb(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && pbomb_arm());
    return 1;
}
static int lua_pilot_bomb_script(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && pbomb_installed && (on == 0.0 || on == 1.0);
    if (ok) {
        pbomb_script = on == 1.0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status ---- */

static int lua_pilot_bomb_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("pilot_bomb_status", out, sizeof(out),
                      accept_ui() ? pbomb_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_bomb/rust_check.h"
#endif
#else
#include "players/slots/pilot_bomb/rust_lua.h"
#endif
