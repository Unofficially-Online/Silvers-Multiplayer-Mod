/* Local audio, Lua surface: gate.local_audio(1), gate.local_audio_status().
 * The probe arms presentation/ui/local_audio.h before the first tick and reads its row.
 * Turn on: native_gate_local_audio (on in every session).
 * History: docs/native/history/local_audio.md */

#ifndef X4MP_RUST_LOCAL_AUDIO /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua).
 *   lua_local_audio(1)          music and the collect sound of this client's own player; 1 armed
 *   lua_local_audio_status()    the LOCAL_AUDIO row */

/* ---- Lua bindings ---- */

static int lua_local_audio(lua_State *L) {
    if (!laud_installed) {
        laud_alert_on = p_lua_tonumber(L, 2) == 1.0;
    }
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && laud_arm());
    return 1;
}
static int lua_local_audio_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("local_audio_status", out, sizeof(out),
                      accept_ui() ? laud_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/local_audio/rust_check.h"
#endif
#else
#include "presentation/ui/local_audio/rust_lua.h"
#endif
