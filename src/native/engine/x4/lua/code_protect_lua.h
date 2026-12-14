/* Code protect, Lua: the script-facing function of x4/code_protect.h, gate.code_protect_status().
 * Moved out of core/gate.c unchanged; core/gate.c includes this file at its place in the unit. */
#ifndef X4MP_RUST_CODE_PROTECT /* the C Lua methods; Rust: rust_lua.h */
/* gate.code_protect_status(): the page-protection counts (x4/code_protect.h; the probe's CODE_PROTECT_STOP). */
static int lua_code_protect_status(lua_State *L) {
    char out[768];
    int n = accept_ui() ? code_protect_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "x4/code_protect/rust_check.h"
#endif
#else
#include "x4/code_protect/rust_lua.h"
#endif
