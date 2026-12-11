/* Render midstep, Lua surface: gate.render_midstep(on), gate.render_midstep_status(),
 * gate.render_present_status(), and render_display's gate.render_pace_status().
 * The probe arms the midstep frame with the first.
 * It reads the RENDER_MIDSTEP, RENDER_PRESENT and RENDER_PACE rows with the others.
 * Turn on: through render_midstep (native_gate_render_midstep, on in every session).
 * History: docs/native/history/render_midstep.md */

#ifndef X4MP_RUST_RENDER_MIDSTEP /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_render_midstep(on)          at arming: rmid_configure
 *   lua_render_midstep_status()     RENDER_MIDSTEP rows and RENDER_MIDSTEP_STOP at the end
 *   lua_render_present_status()     RENDER_PRESENT rows
 *   lua_render_pace_status()        RENDER_PACE rows (render_display.h's rpace_status) */

/* ---- Lua bindings ---- */

static int lua_render_midstep(lua_State *L) {
    p_lua_pushnumber(L, rmid_configure((int)p_lua_tonumber(L, 1), used));
    return 1;
}
static int lua_render_midstep_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("render_midstep_status", out, sizeof(out),
                      accept_ui() ? rmid_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_render_present_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = srow_done("render_present_status", out, sizeof(out),
                      accept_ui() ? rmid_present_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_render_pace_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("render_pace_status", out, sizeof(out),
                      accept_ui() ? rpace_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_midstep/rust_check.h"
#endif
#else
#include "presentation/render/render_midstep/rust_lua.h"
#endif
