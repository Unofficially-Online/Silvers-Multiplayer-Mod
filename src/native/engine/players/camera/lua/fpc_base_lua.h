/* FPC base, Lua surface: gate.fpc_base(1|2) arms the module, gate.fpc_base_status() its row.
 * The probe calls them at arming and for the FPC_BASE row (players/camera/fpc_base.h).
 * Turn on: native_gate_fpc_base = true (on by default) | 'observe'.
 * History: docs/native/history/fpc_base.md */

#ifndef X4MP_RUST_FPC_BASE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.fpc_base(1) on, (2) observe: a seated player's eye base is its seat on every client. */
static int lua_fpc_base(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && fpcb_arm((int)mode));
    return 1;
}
static int lua_fpc_base_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("fpc_base_status", out, sizeof(out), accept_ui() ? fpcb_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/camera/fpc_base/rust_check.h"
#endif
#else
#include "players/camera/fpc_base/rust_lua.h"
#endif
