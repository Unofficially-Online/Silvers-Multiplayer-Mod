/* HUD weapons, Lua surface: gate.hud_weapons(), gate.hud_weapons_status().
 * The probe arms presentation/ui/hud_weapons.h in a session and reads its row.
 * Turn on: native_gate_hud_weapons (on in every session).
 * History: docs/native/history/hud_weapons.md */

#ifndef X4MP_RUST_HUD_WEAPONS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_hud_weapons()           the weapon panel's active weapons by X4's group rule for the player the HUD
 *                               presents; 1 armed
 *   lua_hud_weapons_status()    HUD_WEAPONS_STATUS and HUD_WEAPONS_STOP */

/* ---- Lua bindings ---- */

static int lua_hud_weapons(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && hudw_arm());
    return 1;
}
static int lua_hud_weapons_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("hud_weapons_status", out, sizeof(out),
                      accept_ui() ? hudw_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/hud_weapons/rust_check.h"
#endif
#else
#include "presentation/ui/hud_weapons/rust_lua.h"
#endif
