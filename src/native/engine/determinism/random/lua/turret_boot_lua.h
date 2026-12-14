/* Turret boot (Lua): gate.turret_boot() and gate.turret_boot_status() (determinism/random/turret_boot.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/turret_boot.md */

#ifndef X4MP_RUST_TURRET_BOOT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* Before the load; 1 armed. */
static int lua_turret_boot(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && tboot_arm());
    return 1;
}
static int lua_turret_boot_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? tboot_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/turret_boot/rust_check.h"
#endif
#else
#include "determinism/random/turret_boot/rust_lua.h"
#endif
