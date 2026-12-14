/* Engine event, Lua functions: gate.engine_event(1) keeps a ship's engine-parameter refresh when its controls
 * change hands. Call it after the engine refresh RNG is armed, before the first tick. It answers 1 when the
 * site is ours.
 * Module: determinism/scripts/engine_event.h. */

#ifndef X4MP_RUST_ENGINE_EVENT /* the C Lua methods; Rust: rust_lua.h */
static int lua_engine_event(lua_State *L) {
    const int ok =
            accept_ui() && erng_installed && !stats.issued && p_lua_tonumber(L, 1) == 1.0 && eev_install();
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/engine_event/rust_check.h"
#endif
#else
#include "determinism/scripts/engine_event/rust_lua.h"
#endif
