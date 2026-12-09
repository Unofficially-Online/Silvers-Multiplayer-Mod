/* Speech clock, Lua surface: gate.speech_clock(), gate.speech_clock_status().
 * The probe arms presentation/ui/speech_clock.h before the first tick and reads its row.
 * Turn on: native_gate_speech_clock (on in every session).
 * History: docs/native/history/speech_clock.md */

#ifndef X4MP_RUST_SPEECH_CLOCK /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_speech_clock()           at arming; 1 armed
 *   lua_speech_clock_status()    the SPEECH_CLOCK row */

/* ---- Lua bindings ---- */

static int lua_speech_clock(lua_State *L) {
    p_lua_pushnumber(L, sclock_arm());
    return 1;
}
static int lua_speech_clock_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("speech_clock_status", out, sizeof(out),
                      accept_ui() ? sclock_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/speech_clock/rust_check.h"
#endif
#else
#include "presentation/ui/speech_clock/rust_lua.h"
#endif
