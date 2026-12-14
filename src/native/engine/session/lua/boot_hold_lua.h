/* Boot hold, Lua surface: gate.boot_hold() arms the hold, gate.boot_hold_status() reads its row.
 * Turn on: native_gate_boot_hold = true, on in every session.
 * Module: session/boot_hold.h. History: docs/native/history/boot_hold.md */

#ifndef X4MP_RUST_BOOT_HOLD /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_boot_hold(lua_State *L) {
    p_lua_pushnumber(L, boot_hold_arm());
    return 1;
}

/* ---- Status ---- */

static int lua_boot_hold_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("boot_hold_status", out, sizeof(out),
                      accept_ui() ? boot_hold_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/boot_hold/rust_check.h"
#endif
#else
#include "session/boot_hold/rust_lua.h"
#endif
