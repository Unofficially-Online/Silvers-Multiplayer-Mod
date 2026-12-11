/* Parked, Lua surface: gate.parked(N), gate.parked_status().
 * The probe arms presentation/render/parked.h before the boot, like gate.render_frames: no UI thread yet.
 * Turn on: native_gate_parked = {slot = K, every = N} (the launcher sets it; off in other sessions).
 * History: docs/native/history/parked.md */

#ifndef X4MP_RUST_PARKED /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua).
 *   lua_parked(N)          before the boot: N = 0 no picture, N >= 1 one step of every N drawn; after the
 *                          start it only confirms
 *   lua_parked_status()    the PARKED and PARKED_STOP rows */

/* ---- Lua bindings ---- */

static int lua_parked(lua_State *L) {
    p_lua_pushnumber(L, park_configure(p_lua_tonumber(L, 1), used));
    return 1;
}
static int lua_parked_status(lua_State *L) {
    char text[256];
    text[0] = 0;
    int n = srow_done("parked_status", text, sizeof(text), park_status(text, sizeof(text)));
    if (n > 0) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/parked/rust_check.h"
#endif
#else
#include "presentation/render/parked/rust_lua.h"
#endif
