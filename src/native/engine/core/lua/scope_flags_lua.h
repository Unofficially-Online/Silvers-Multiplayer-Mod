/* Scope flags (Lua): gate.scope_flags and gate.scope_flags_status (core/scope_flags.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/scope_flags.md */

#ifndef X4MP_RUST_SCOPE_FLAGS /* the C Lua methods; Rust: rust_lua.h */
/* native_gate_scope_flags: 1 on, 2 'verify', 5 'active', 6 'active_verify'. */
static int lua_scope_flags(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    const int active = n == 5 || n == 6; /* 5, 6: 1, 2 with 'active' */
    if (active) {
        n -= 4;
    }
    const int ok = accept_ui() && (n == 1 || n == 2) && scf_arm((int)n);
    if (ok) {
        scf_active = active;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_scope_flags_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("scope_flags_status", out, sizeof(out), scf_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/scope_flags/rust_check.h"
#endif
#else
#include "core/scope_flags/rust_lua.h"
#endif
