/* The Lua probe arms exactly the next load. Report the last result through the usual status guard. */
#ifndef X4MP_RUST_ID_MAPS /* the C Lua methods; Rust: rust_lua.h */
static int lua_id_maps(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && idm_arm());
    return 1;
}

static int lua_id_maps_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    const int n = srow_done("id_maps_status", out, sizeof(out), idm_status(out, sizeof(out)));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/creation/id_maps/rust_check.h"
#endif
#else
#include "determinism/creation/id_maps/rust_lua.h"
#endif
