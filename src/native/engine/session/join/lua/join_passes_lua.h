/* Join passes, Lua surface: gate.join_passes_admit(1) arms the module, gate.join_passes_status() its row.
 * Turn on: native_gate_join_passes_admit, a join default: on in every play session with joinable slots.
 * Module: session/join/join_passes.h. History: docs/native/history/join_passes.md */

#ifndef X4MP_RUST_JOIN_PASSES /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_join_passes_admit(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && on == 1 && jpass_arm());
    return 1;
}
static int lua_join_passes_status(lua_State *L) {
    char out[160];
    int n = accept_ui() ? jpass_status(out, sizeof(out)) : 0;
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/join/join_passes/rust_check.h"
#endif
#else
#include "session/join/join_passes/rust_lua.h"
#endif
