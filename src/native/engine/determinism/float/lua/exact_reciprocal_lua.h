/* Exact reciprocal (Lua): gate.exact_reciprocal and gate.exact_reciprocal_status.
 * Module: determinism/float/exact_reciprocal.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/exact_reciprocal.md */

#ifndef X4MP_RUST_EXACT_RECIPROCAL /* the C Lua methods; Rust: rust_lua.h */
/* From the probe, before the first frame: RCPSS and RSQRTSS become exact division and square root. */
static int lua_exact_reciprocal(lua_State *L) {
    const int armed = xrcp_arm();
    if (armed) {
        arng_arm();
    }
    p_lua_pushnumber(L, armed);
    return 1;
}
static int lua_exact_reciprocal_status(lua_State *L) {
    char out[640];
    int n = accept_ui() ? xrcp_status(out, sizeof(out)) : 0;
    if (n) {
        const int m = arng_status(out + n, sizeof(out) - (size_t)n);
        n = m ? n + m : 0;
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/float/exact_reciprocal/rust_check.h"
#endif
#else
#include "determinism/float/exact_reciprocal/rust_lua.h"
#endif
