/* FP env (Lua): gate.fp_env and gate.fp_env_status.
 * Module: determinism/float/fp_env.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/fp_env.md */

#ifndef X4MP_RUST_FP_ENV /* the C Lua methods; Rust: rust_lua.h */
/* fp_env(mode), from the probe: 'default' (MXCSR 0x1f80 on every X4 thread) or 'observe'. */
static int lua_fp_env(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 7 && !memcmp(mode, "default", 7)   ? FPENV_DEFAULT
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? FPENV_OBSERVE
                                                                 : FPENV_OFF;
    p_lua_pushnumber(L, m != FPENV_OFF && fpenv_arm(m));
    return 1;
}
static int lua_fp_env_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? fpenv_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/float/fp_env/rust_check.h"
#endif
#else
#include "determinism/float/fp_env/rust_lua.h"
#endif
