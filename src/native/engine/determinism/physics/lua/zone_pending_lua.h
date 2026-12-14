/* Zone pending (Lua): gate.zone_pending(1) and gate.zone_pending_status()
 * (determinism/physics/zone_pending.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/zone_pending.md */

#ifndef X4MP_RUST_ZONE_PENDING /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* Once the pilot modules are armed. */
static int lua_zone_pending(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && zpend_arm());
    return 1;
}
static int lua_zone_pending_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("zone_pending_status", out, sizeof(out), zpend_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/zone_pending/rust_check.h"
#endif
#else
#include "determinism/physics/zone_pending/rust_lua.h"
#endif
