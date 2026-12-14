/* Economy load (Lua): gate.economy_load_rng() and gate.economy_load_rng_status()
 * (determinism/random/economy_load.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/economy_load.md */

#ifndef X4MP_RUST_ECONOMY_LOAD /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* Before the snapshot load; 1 armed. */
static int lua_economy_load_rng(lua_State *L) {
    p_lua_pushnumber(L, eco_arm());
    return 1;
}
static int lua_economy_load_rng_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("economy_load_rng_status", out, sizeof(out),
                      accept_ui() ? eco_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/economy_load/rust_check.h"
#endif
#else
#include "determinism/random/economy_load/rust_lua.h"
#endif
