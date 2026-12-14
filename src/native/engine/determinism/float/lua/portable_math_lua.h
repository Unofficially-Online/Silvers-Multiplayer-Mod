/* Portable math (Lua): gate.portable_math and gate.portable_math_status.
 * Module: determinism/float/portable_math.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/portable_math.md */

#ifndef X4MP_RUST_PORTABLE_MATH /* the C Lua methods; Rust: rust_lua.h */
/* From the probe, before the first frame: X4's CRT math entries and sin/cos helpers run our portable math. */
static int lua_portable_math(lua_State *L) {
    p_lua_pushnumber(L, pmath_arm());
    return 1;
}
static int lua_portable_math_status(lua_State *L) {
    char out[320];
    int n = accept_ui() ? pmath_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/float/portable_math/rust_check.h"
#endif
#else
#include "determinism/float/portable_math/rust_lua.h"
#endif
