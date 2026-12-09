/* Escort present, Lua surface: arming, this client's escort set, the status row.
 * The probe arms presentation/render/escort_present.h; the replay's Lua core sets the escorts twice a second.
 * Turn on: native_gate_escort_present (on in every session).
 * History: docs/native/history/escort_present.md */

#ifndef X4MP_RUST_ESCORT_PRESENT /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread).
 *   lua_escort_present(1)          the probe, at arming: the two colour hooks; 1 armed
 *   lua_escort_present_set(text)   tools/dev/native_gate_ui_replay_core.lua: 'id,id,...', the protectors of
 *                                  this client's player as decimal runtime IDs, ESC_MAX at most; '' clears
 *   lua_escort_present_status()    the probe: the ESCORT_PRESENT row */

/* ---- Lua bindings ---- */

static int lua_escort_present(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && esc_arm());
    return 1;
}
static int lua_escort_present_set(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    uint64_t ids[ESC_MAX];
    unsigned n = 0;
    int ok = accept_ui() && esc_armed && text && size < ESC_MAX * 21u;
    while (ok && *text) {
        char *end = NULL;
        unsigned long long value = strtoull(text, &end, 10);
        if (end == text || n >= ESC_MAX || !value) {
            ok = 0;
            break;
        }
        ids[n++] = (uint64_t)value;
        text = end;
        if (*text == ',') {
            text++;
        } else if (*text) {
            ok = 0;
        }
    }
    p_lua_pushnumber(L, ok && esc_set(ids, n));
    return 1;
}
static int lua_escort_present_status(lua_State *L) {
    char out[160];
    out[0] = 0;
    int n = srow_done("escort_present_status", out, sizeof(out), esc_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/escort_present/rust_check.h"
#endif
#else
#include "presentation/render/escort_present/rust_lua.h"
#endif
