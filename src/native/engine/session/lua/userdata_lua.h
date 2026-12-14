/* Userdata view, Lua surface: gate.userdata_view(1) arms it on the UI thread before the snapshot load, and
 * gate.userdata_status() reads its row. gate.userdata_state() is a saver's documents for the join package;
 * gate.userdata_restore(text) makes them a joiner's documents, before its first tick.
 * Turn on: native_gate_userdata_view, on in every session (Windows gate).
 * Module: session/userdata.h. History: docs/native/history/userdata.md */

#ifndef X4MP_RUST_USERDATA /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_userdata_view(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && udv_arm());
    return 1;
}
static int lua_userdata_status(lua_State *L) {
    char out[768];
    int n = accept_ui() ? udv_status(out, sizeof(out)) : 0;
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}

/* ---- The join's documents ---- */

static int lua_userdata_state(lua_State *L) {
    static char out[UDV_STATE_MAX];
    int n = accept_ui() && udv_armed ? udv_state(out, sizeof(out)) : 0;
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_userdata_restore(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L,
                     accept_ui() && udv_armed && text && strlen(text) == length && udv_restore_state(text));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/userdata/rust_check.h"
#endif
#else
#include "session/userdata/rust_lua.h"
#endif
