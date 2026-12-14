/* Gravidar turn, Lua functions: gate.gravidar_turn(divisor[, N]) arms it before the first admitted frame,
 * divisor 20 or 40, N the measurement's period in ticks.
 * Module: determinism/scripts/radar/gravidar_turn.h. */

#ifndef X4MP_RUST_GRAVIDAR_TURN /* the C Lua methods; Rust: rust_lua.h */
static int lua_gravidar_turn(lua_State *L) {
    const double divisor = p_lua_tonumber(L, 1), every = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, accept_ui() && (divisor == 20 || divisor == 40) && isfinite(every) && every >= 0 &&
                                every <= 100000 && floor(every) == every &&
                                gturn_arm((unsigned)divisor, (unsigned)every));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_turn/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_turn/rust_lua.h"
#endif
