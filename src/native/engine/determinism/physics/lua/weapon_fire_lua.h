/* Weapon fire (Lua): gate.weapon_fire_rng() and gate.weapon_fire_rng_status()
 * (determinism/physics/weapon_fire.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/weapon_fire.md */

#ifndef X4MP_RUST_WEAPON_FIRE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_weapon_fire_rng(lua_State *L) {
    p_lua_pushnumber(L, wfire_arm());
    return 1;
}
static int lua_weapon_fire_rng_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("weapon_fire_rng_status", out, sizeof(out),
                      accept_ui() ? wfire_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/weapon_fire/rust_check.h"
#endif
#else
#include "determinism/physics/weapon_fire/rust_lua.h"
#endif
