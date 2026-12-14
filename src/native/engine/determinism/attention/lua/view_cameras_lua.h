/* View cameras (Lua): gate.view_cameras, gate.view_cameras_animated and gate.view_cameras_status.
 * Module: determinism/attention/view_cameras.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/view_cameras.md */

#ifndef X4MP_RUST_VIEW_CAMERAS /* the C Lua methods; Rust: rust_lua.h */
/* view_cameras(1): native_gate_view_cameras, after view points and view triggers, before the first tick. */
static int lua_view_cameras(lua_State *L) {
    int ok = 0;
    if (p_lua_tonumber(L, 1) == 1.0 && accept_ui() && view_lock_ready) {
        EnterCriticalSection(&view_lock);
        ok = vcam_arm();
        LeaveCriticalSection(&view_lock);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* view_cameras_animated(1), after gate.view_cameras(1) and before the first tick.
 * CameraAnimated shots are noted as camera shots are (native_gate_view_cameras_animated). */
static int lua_view_cameras_animated(lua_State *L) {
    int ok = 0;
    if (p_lua_tonumber(L, 1) == 1.0 && accept_ui() && view_lock_ready) {
        EnterCriticalSection(&view_lock);
        ok = vcam_animated_arm();
        LeaveCriticalSection(&view_lock);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_view_cameras_status(lua_State *L) {
    char text[512];
    int n = 0;
    text[0] = 0;
    if (view_lock_ready) {
        EnterCriticalSection(&view_lock);
        n = vcam_status(text, sizeof(text));
        LeaveCriticalSection(&view_lock);
    } else {
        n = vcam_status(text, sizeof(text));
    }
    n = srow_done("view_cameras_status", text, sizeof(text), n);
    if (n > 0) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/view_cameras/rust_check.h"
#endif
#else
#include "determinism/attention/view_cameras/rust_lua.h"
#endif
