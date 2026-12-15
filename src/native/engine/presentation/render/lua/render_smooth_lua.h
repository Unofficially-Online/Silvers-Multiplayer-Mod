/* ---- render_smooth (a diagnostic, reads only): gate.render_smooth(on), _status(part) ---- */

#ifndef X4MP_RUST_RENDER_SMOOTH /* the C Lua methods; Rust: rust_lua.h */
static int lua_render_smooth(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && rsm_arm((int)on));
    return 1;
}
static int lua_render_smooth_status(lua_State *L) {
    char out[1024];
    const double part = p_lua_tonumber(L, 1);
    out[0] = 0;
    int n = srow_done("render_smooth_status", out, sizeof(out),
                      accept_ui() && part >= 0 && part <= RSM_CATS && floor(part) == part
                              ? rsm_status(out, sizeof(out), (unsigned)part)
                              : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_smooth/rust_check.h"
#endif
#else
#include "presentation/render/render_smooth/rust_lua.h"
#endif
