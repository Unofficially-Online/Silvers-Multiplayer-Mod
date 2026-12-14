/* Join pctl, Lua surface: gate.join_pctl(1) arms the module, gate.join_pctl_state() reads the controller
 * words it carries, gate.join_pctl_status() its row.
 * Turn on: native_gate_join_pctl, a join default: on in every play session with joinable slots.
 * Module: session/join/join_pctl.h. History: docs/native/history/join_pctl.md */

#ifndef X4MP_RUST_JOIN_PCTL /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_join_pctl(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1 && jpctl_arm());
    return 1;
}

/* ---- State and status ---- */

static int lua_join_pctl_state(lua_State *L) {
    static char out[64 + 16 * PJOIN_PCTL_WORDS];
    int n = accept_ui() ? jpctl_state(out, sizeof(out)) : 0;
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_join_pctl_status(lua_State *L) {
    char out[96];
    int n = jpctl_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/join/join_pctl/rust_check.h"
#endif
#else
#include "session/join/join_pctl/rust_lua.h"
#endif
