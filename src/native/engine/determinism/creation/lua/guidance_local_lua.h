/* Guidance local (Lua): gate.guidance_local and gate.guidance_local_status.
 * Module: determinism/creation/guidance_local.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/guidance_local.md */

#ifndef X4MP_RUST_GUIDANCE_LOCAL /* the C Lua methods; Rust: rust_lua.h */
/* From the probe, right after gate.runtime_ids_local. */
static int lua_guidance_local(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && glocal_arm());
    return 1;
}
static int lua_guidance_local_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("guidance_local_status", out, sizeof(out),
                      accept_ui() ? glocal_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/creation/guidance_local/rust_check.h"
#endif
#else
#include "determinism/creation/guidance_local/rust_lua.h"
#endif
