/* Speech local, Lua surface: arming, the step's frame, a conversation's speaker, the status and the rows.
 * The probe arms presentation/ui/speech_local.h and calls its frame once per step; the replay notes speakers.
 * Turn on: native_gate_speech_local (on in every session).
 * History: docs/native/history/speech_local.md */

#ifndef X4MP_RUST_SPEECH_LOCAL /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread).
 *   lua_speech_local()            the probe, before the first tick, after the speak timer; 1 armed
 *   lua_speech_conv_note(id, k)   tools/dev/native_gate_ui_replay_core.lua: at the apply of slot k's
 *                                 conversation start, the person (a decimal runtime ID) speaks for slot k;
 *                                 1 noted
 *   lua_speech_local_frame()      the probe, once per step: the step's answer
 *   lua_speech_local_status()     the probe: SPEECH_LOCAL, with input_feedback's part
 *   lua_speech_local_rows()       the probe: the SPEECH_* and INPUT_FEEDBACK rows since the last call, one
 *                                 per line; nil when none */

/* ---- Lua bindings ---- */

static int lua_speech_local(lua_State *L) {
    p_lua_pushnumber(L, spl_arm());
    return 1;
}
static int lua_speech_conv_note(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t id = 0;
    const double slot = p_lua_tonumber(L, 2);
    if (!accept_ui() || !text || !length || length > 20 || !(slot >= 1.0 && slot <= (double)PILOT_SLOTS)) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    for (size_t i = 0; i < length; i++) {
        if (text[i] < '0' || text[i] > '9') {
            p_lua_pushnumber(L, 0);
            return 1;
        }
        id = id * 10u + (uint64_t)(text[i] - '0');
    }
    spl_conv_note(id, (unsigned)slot);
    p_lua_pushnumber(L, spl_armed && id ? 1 : 0);
    return 1;
}
static int lua_speech_local_frame(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? spl_frame() : 0);
    return 1;
}
static int lua_speech_local_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = accept_ui() ? spl_status(out, sizeof(out)) : 0;
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int m = ifb_status(out + n, sizeof(out) - (size_t)n);
        n = m > 0 ? n + m : 0;
    } /* the input feedback's part (presentation/ui/input_feedback.h) */
    n = srow_done("speech_local_status", out, sizeof(out),
                  n); /* after both parts: the second one not fitting is a cut too, not nil */
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_speech_local_rows(lua_State *L) {
    static char out[SPL_ROWS * 420 + IFB_ROWS * 200 + 16];
    int n = accept_ui() ? spl_rows_text(out, sizeof(out)) : 0;
    if (accept_ui()) {
        n += ifb_rows_text(out + n,
                           sizeof(out) -
                                   (size_t)n); /* INPUT_FEEDBACK rows (presentation/ui/input_feedback.h) */
    }
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/speech_local/rust_check.h"
#endif
#else
#include "presentation/ui/speech_local/rust_lua.h"
#endif
