/* UI frames, Lua surface: gate.ui_frames(mode, notice, echo), gate.ui_frames_status(),
 * gate.ui_frames_extra().
 * The probe's calls into ui_frames.h: arm it, read its status row, ask whether an extra frame's UI pass runs.
 * Turn on: native_gate_ui_frames (on in every session; needs native_gate_render_fps).
 * History: docs/native/history/ui_frames.md */

#ifndef X4MP_RUST_UI_FRAMES /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_ui_frames(mode, notice, echo)  at arming, after gate.render_frames: 1 on, 2 'observe', 0 off;
 *                             notice / echo 1: the waiting HUD (presentation/ui/stall_ui.h) with ui_frames on
 *   lua_ui_frames_status()    the UI_FRAMES row (tick log) and UI_FRAMES_STOP at the end
 *   lua_ui_frames_extra()     onUpdate: 1 inside an extra frame's UI pass (presentation only then) */

/* ---- Lua bindings ---- */

static int lua_ui_frames(lua_State *L) {
    int ok = uif_configure((int)p_lua_tonumber(L, 1), used);
    if (ok && !used) {
        const int on = uif_mode == UIF_ON;
        stall_configure(on && p_lua_tonumber(L, 2) == 1, on && p_lua_tonumber(L, 3) == 1);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_ui_frames_status(lua_State *L) {
    char out[1280];
    out[0] = 0;
    int n = srow_done("ui_frames_status", out, sizeof(out), accept_ui() ? uif_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* 1 inside an extra frame's UI pass: the probe's per-step frame waits for the step. */
static int lua_ui_frames_extra(lua_State *L) {
    p_lua_pushnumber(L, InterlockedCompareExchange(&uif_extra, 0, 0) != 0);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/ui_frames/rust_check.h"
#endif
#else
#include "presentation/ui/ui_frames/rust_lua.h"
#endif
