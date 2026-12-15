/* Engine RNG (Lua): gate.engine_refresh_rng() and gate.engine_refresh_rng_status()
 * (determinism/random/engine_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/engine_rng.md */

#ifndef X4MP_RUST_ENGINE_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_engine_refresh_rng(lua_State *L) {
    p_lua_pushnumber(L, erng_arm());
    return 1;
}
/* The ENGINE_REFRESH_RNG row, then the engine events' fields (determinism/scripts/engine_event.h). */
static int lua_engine_refresh_rng_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = accept_ui() ? erng_status(out, sizeof(out)) : 0;
    if (n > 0) {
        n += eev_status(out + n, sizeof(out) - (size_t)n);
    }
    n = srow_done("engine_refresh_rng_status", out, sizeof(out), n);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/engine_rng/rust_check.h"
#endif
#else
#include "determinism/random/engine_rng/rust_lua.h"
#endif
