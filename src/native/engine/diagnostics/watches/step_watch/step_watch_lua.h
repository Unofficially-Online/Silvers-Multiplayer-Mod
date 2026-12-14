/* Step watch, Lua surface: gate.step_watch(ms) arms it, gate.step_watch_status() reads its row.
 * Both are process-wide like the crash note: armed at load, before gate.start names the UI thread, so
 * neither asks accept_ui.
 * Turn on: native_gate_step_watch = 2000 ms in every session (needs native_gate_crash_note); false: off.
 * Module: diagnostics/watches/step_watch.h. History: docs/native/history/step_watch.md */

#ifndef X4MP_RUST_STEP_WATCH /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_step_watch(lua_State *L) {
    double ms = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(ms) && ms >= 500 && ms <= 600000 && floor(ms) == ms &&
                                swatch_arm((unsigned)ms));
    return 1;
}
static int lua_step_watch_status(lua_State *L) {
    char out[384];
    int n = swatch_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/watches/step_watch/rust_check.h"
#endif
#else
#include "diagnostics/watches/step_watch/rust_lua.h"
#endif
