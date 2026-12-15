/* Pose local, Lua surface: gate.pose_local(mode, k) (1 count, 2 on, 0 off; true when it stands so),
 * gate.pose_local_status() (the POSE_LOCAL row). The C build has no pose local: nil. Module:
 * presentation/render/pose_local.h. */

#ifndef X4MP_RUST_POSE_LOCAL /* the C Lua methods; Rust: rust_lua.h */
static int lua_pose_local(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
static int lua_pose_local_status(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/pose_local/rust_check.h"
#endif
#else
#include "presentation/render/pose_local/rust_lua.h"
#endif
