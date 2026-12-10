/* Script RNG MD checks, Lua functions: gate.md_timed_rng() arms them before the load, after the script RNG;
 * md_timed_rng_status() reads them.
 * Module: determinism/scripts/md/script_rng_md.h. */

#ifndef X4MP_RUST_SCRIPT_RNG_MD /* the C Lua methods; Rust: rust_lua.h */
static int lua_md_timed_rng(lua_State *L) {
    p_lua_pushnumber(L, md_timed_arm());
    return 1;
}
static int lua_md_timed_rng_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("md_timed_rng_status", out, sizeof(out),
                      accept_ui() ? md_timed_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/md/script_rng_md/rust_check.h"
#endif
#else
#include "determinism/scripts/md/script_rng_md/rust_lua.h"
#endif
