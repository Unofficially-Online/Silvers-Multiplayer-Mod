/* Gravidar players, Lua functions: gate.gravidar_players([N]) arms it after the overlap, N the measurement's
 * period in ticks (none or 0: always on); gravidar_scanned() arms the scanned marks;
 * gravidar_players_status() reads them. Both arm on the UI thread before the first admitted frame.
 * Module: determinism/scripts/radar/gravidar_players.h. */

#ifndef X4MP_RUST_GRAVIDAR_PLAYERS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_gravidar_players(lua_State *L) {
    const double every = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && isfinite(every) && every >= 0 && every <= 100000 &&
                                floor(every) == every && gplay_arm((unsigned)every));
    return 1;
}
/* native_gate_gravidar_scanned */
static int lua_gravidar_scanned(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && gscan_arm());
    return 1;
}

/* ---- Status ---- */

static int lua_gravidar_players_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("gravidar_players_status", out, sizeof(out),
                      accept_ui() ? gplay_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_players/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_players/rust_lua.h"
#endif
