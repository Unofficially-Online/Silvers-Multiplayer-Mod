/* Texture find, Lua surface: gate.texture_find(), gate.texture_find_status().
 * The probe arms presentation/render/texture_find.h and reads its row.
 * Turn on: native_gate_texture_find (on in every session).
 * History: docs/native/history/texture_find.md */

#ifndef X4MP_RUST_TEXTURE_FIND /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_texture_find()           at arming; 1 armed
 *   lua_texture_find_status()    the TEXTURE_FIND row */

/* ---- Lua bindings ---- */

static int lua_texture_find(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && txf_arm());
    return 1;
}
static int lua_texture_find_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("texture_find_status", out, sizeof(out), txf_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/texture_find/rust_check.h"
#endif
#else
#include "presentation/render/texture_find/rust_lua.h"
#endif
