/* Render frames, Lua surface: gate.render_frames(fps), gate.render_frames_status(), gate.render_split().
 * The probe arms the render-only frames with the first and reads the RENDER_FRAMES rows with the second.
 * The third is the last step's frame time split into simulation and the rest (census_perf.py, syncview).
 * Turn on: through render_frames (native_gate_render_fps = 240 in every session).
 * History: docs/native/history/render_frames.md */

#ifndef X4MP_RUST_RENDER_FRAMES /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_render_frames(fps)        at arming, before the start: rf_configure
 *   lua_render_frames_status()    the RENDER_FRAMES rows and RENDER_FRAMES_STOP at the end
 *   lua_render_split()            once per step (the probe, syncview): the step's frame time split */

/* ---- Lua bindings ---- */

static int lua_render_frames(lua_State *L) {
    p_lua_pushnumber(L, rf_configure(p_lua_tonumber(L, 1), used));
    return 1;
}
static int lua_render_frames_status(lua_State *L) {
    char out[3072];
    out[0] = 0;
    int n = srow_done("render_frames_status", out, sizeof(out),
                      accept_ui() ? rf_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_render_split(lua_State *L) {
    char out[160];
    int n = accept_ui() ? rf_split(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_frames/rust_check.h"
#endif
#else
#include "presentation/render/render_frames/rust_lua.h"
#endif
