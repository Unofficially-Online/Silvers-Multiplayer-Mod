/* Faction present, Lua surface: gate.faction_present(1), gate.faction_discover(1),
 * gate.faction_present_status() and gate.faction_present_open() (players/factions/faction_present.h).
 * The probe arms it once the presentation and the trade family are armed; the Lua cores ask _open.
 * Turn on: native_gate_faction_present and native_gate_faction_discover (both on by default).
 * History: docs/native/history/faction_present.md */

#ifndef X4MP_RUST_FACTION_PRESENT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.faction_discover(1): a player's own faction discovers the zone, sector and cluster its ship enters;
 * after gate.faction_present(1). 1 on. */
static int lua_faction_discover(lua_State *L) {
    const int on = p_lua_tonumber(L, 1) == 1.0 && accept_ui() && fpres_armed;
    if (on) {
        fpres_discover_on = 1;
    }
    p_lua_pushnumber(L, on);
    return 1;
}
static int lua_faction_present(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && fpres_arm());
    return 1;
}

/* ---- Status ---- */

static int lua_faction_present_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("faction_present_status", out, sizeof(out), fpres_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
/* 1 while this client's own faction stands in the player faction's place: the Lua cores then name their own
 * faction "player", as the stock menus do. */
static int lua_faction_present_open(lua_State *L) {
    p_lua_pushnumber(L, fpres_open && GetCurrentThreadId() == ui_thread);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/factions/faction_present/rust_check.h"
#endif
#else
#include "players/factions/faction_present/rust_lua.h"
#endif
