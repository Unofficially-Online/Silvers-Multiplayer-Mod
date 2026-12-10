/* Build RNG (Lua): gate.build_rng() and gate.build_rng_status() (determinism/random/build_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/build_rng.md */

#ifndef X4MP_RUST_BUILD_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_build_rng(lua_State *L) {
    p_lua_pushnumber(L, brng_arm());
    return 1;
}
static int lua_build_rng_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? brng_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/build_rng/rust_check.h"
#endif
#else
#include "determinism/random/build_rng/rust_lua.h"
#endif
