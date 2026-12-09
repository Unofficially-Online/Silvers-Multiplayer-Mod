/* Anim listeners, Lua surface: the probe arms presentation/render/anim_listeners.h and reads its rows.
 * gate.anim_listeners(mode) once the pilot modules are armed; gate.anim_watch is a diagnostic beside it.
 * Turn on: native_gate_anim_listeners (on in every session); native_gate_anim_watch for the watch.
 * History: docs/native/history/anim_listeners.md */

#ifndef X4MP_RUST_ANIM_LISTENERS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_anim_listeners(1|2)        1 the scopes and cache builds, 2 the scopes only ('scopes'); 1 armed
 *   lua_anim_listeners_status()    the ANIM_LISTENERS row
 *   lua_anim_watch(runtime, ...)   the objects whose set-states become ANIM_SET_ROWs: eight at most, none
 *                                  turns it off; answers the count watched
 *   lua_anim_watch_row(i)          ANIM_SET_ROW i, nil when not there yet
 *   lua_anim_listeners_row(i)      served post i (ANIM_SERVED_ROW), nil when not there yet */

/* ---- Lua bindings ---- */

static int lua_anim_listeners(lua_State *L) {
    double mode = p_lua_tonumber(L, 1); /* 1: the scopes and cache builds, 2: the scopes only ('scopes') */
    p_lua_pushnumber(L, (mode == 1.0 || mode == 2.0) && accept_ui() && animl_arm(mode == 1.0));
    return 1;
}
static int lua_anim_listeners_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("anim_listeners_status", out, sizeof(out), animl_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
static int lua_anim_watch(lua_State *L) {
    unsigned n = 0;
    for (int i = 1; i <= (int)ANIMW_MAX; i++) {
        const double v = p_lua_tonumber(L, i);
        if (isfinite(v) && v >= 1 && v <= 2199023255551.0 && floor(v) == v) {
            animw_watch[n++] = (uint64_t)v;
        }
    }
    animw_count = accept_ui() ? n : 0;
    p_lua_pushnumber(L, (double)animw_count);
    return 1;
}
static int lua_anim_watch_row(lua_State *L) {
    const double i = p_lua_tonumber(L, 1);
    char out[256];
    int n;
    if (!isfinite(i) || i < 0 || !(n = animw_row_text((uint64_t)i, out, sizeof(out)))) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
static int lua_anim_listeners_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = animl_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/anim_listeners/rust_check.h"
#endif
#else
#include "presentation/render/anim_listeners/rust_lua.h"
#endif
