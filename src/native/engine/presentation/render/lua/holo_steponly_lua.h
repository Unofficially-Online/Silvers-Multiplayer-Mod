/* Holo maps on step frames only, Lua surface: gate.holo_steponly(mode) (1 HUD holo maps, 2 all, 0 off; true when it
 * stands so), gate.holo_steponly_status() (the HOLO_STEPONLY row). The C build has none: nil. Module:
 * presentation/render/holo_steponly.h. */

#ifndef X4MP_RUST_HOLO_STEPONLY /* the C Lua methods; Rust: rust_lua.h */
static int lua_holo_steponly(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
static int lua_holo_steponly_status(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/holo_steponly/rust_check.h"
#endif
#else
#include "presentation/render/holo_steponly/rust_lua.h"
#endif
