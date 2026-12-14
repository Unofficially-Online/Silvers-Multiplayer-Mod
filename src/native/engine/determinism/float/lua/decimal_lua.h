/* Decimal (Lua): gate.decimal and gate.decimal_status.
 * Module: determinism/float/decimal.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/decimal.md */

#ifndef X4MP_RUST_DECIMAL /* the C Lua methods; Rust: rust_lua.h */
/* From the probe, before the first admitted frame: the saved-value readers go to portable_decimal.c. */
static int lua_decimal(lua_State *L) {
    p_lua_pushnumber(L, pdec_arm());
    return 1;
}
static int lua_decimal_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? pdec_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/float/decimal/rust_check.h"
#endif
#else
#include "determinism/float/decimal/rust_lua.h"
#endif
