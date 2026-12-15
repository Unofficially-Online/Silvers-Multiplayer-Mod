/* View scenes (Lua): gate.view_scenes_anchor, gate.view_scenes_arrival. gate.region_camera('view_scenes')
 * arms the module.
 * Module: determinism/attention/view_scenes.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/view_scenes.md */

#ifndef X4MP_RUST_VIEW_SCENES /* the C Lua methods; Rust: rust_lua.h */
/* view_scenes_anchor(mode), before the scenes are made.
 * 'latch' (the default): scene A on the latch; 'native': X4's camera call. */
static int lua_view_scenes_anchor(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    const int m = mode && length == 5 && !memcmp(mode, "latch", 5)    ? 1
                  : mode && length == 6 && !memcmp(mode, "native", 6) ? 0
                                                                      : -1;
    if (m >= 0 && accept_ui() && !vsc_created) {
        vsc_anchor_latch = m;
    }
    p_lua_pushnumber(L, m >= 0 && vsc_anchor_latch == m);
    return 1;
}
/* view_scenes_arrival(on): native_gate_teleport_arrival_scene (walk.h vsc_arrival_note), before the first
 * tick. 1 when the switch is now as asked. */
static int lua_view_scenes_arrival(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    if ((on == 0 || on == 1) && accept_ui() && !stats.issued) {
        vsc_arrival_on = on == 1;
    }
    p_lua_pushnumber(L, (on == 0 || on == 1) && vsc_arrival_on == (on == 1));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/view_scenes/rust_check.h"
#endif
#else
#include "determinism/attention/view_scenes/rust_lua.h"
#endif
