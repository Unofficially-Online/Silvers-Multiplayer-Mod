/* Physics calls (Lua): gate.physics_calls() and gate.physics_calls_status()
 * (determinism/physics/physics_calls.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/physics_calls.md */

#ifndef X4MP_RUST_PHYSICS_CALLS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* native_gate_physics_calls; 1 armed. */
static int lua_physics_calls(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && phyc_arm());
    return 1;
}
static int lua_physics_calls_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("physics_calls_status", out, sizeof(out), phyc_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/physics_calls/rust_check.h"
#endif
#else
#include "determinism/physics/physics_calls/rust_lua.h"
#endif
