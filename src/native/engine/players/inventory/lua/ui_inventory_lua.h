/* UI inventory family, Lua surface: arming, a click's recording scope, a slot's player, the status row.
 * gate.ui_inventory(), gate.ui_inventory_scope(1|0), gate.ui_inventory_player(slot),
 * gate.ui_inventory_status(). Used by the probe and tools/dev/native_gate_ui_inventory_core.lua.
 * Turn on: the 'inventory' family of native_gate_ui_replay (on by default).
 * History: docs/native/history/ui_inventory.md */

#ifndef X4MP_RUST_UI_INVENTORY /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.ui_inventory(): 1, or 0 and the reason. After gate.ui_replay and gate.ui_guard, before step 1. */
static int lua_ui_inventory(lua_State *L) {
    int ok = accept_ui() && uiinv_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, uiinv_why, strlen(uiinv_why));
    return 2;
}

/* ---- A click's scope ---- */

/* gate.ui_inventory_scope(1): opens it (1, or 0 when the family cannot capture now).
 * gate.ui_inventory_scope(0): closes it: the recorded rows, or nil and 'lost' (the click is refused). */
static int lua_ui_inventory_scope(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    if (!accept_ui()) {
        p_lua_pushnil(L);
        return 1;
    }
    if (on == 1) {
        p_lua_pushnumber(L, uiinv_scope_begin());
        return 1;
    }
    int lost = 0;
    const char *rows = uiinv_scope_end(&lost);
    if (lost) {
        p_lua_pushnil(L);
        p_lua_pushlstring(L, "lost", 4);
        return 2;
    }
    p_lua_pushlstring(L, rows, strlen(rows));
    return 1;
}

/* ---- A slot's player entity ---- */

/* gate.ui_inventory_player(slot): the runtime ID (decimal) of slot's own player entity, nil when it has none
 * now. Read only. Client k's menus see slot 1's entity as "the player", so the Lua half reads slot k's by
 * this ID. */
static int lua_ui_inventory_player(lua_State *L) {
    double slot = p_lua_tonumber(L, 1);
    uint64_t id = 0;
    char text[24];
    const unsigned char *player =
            accept_ui() && isfinite(slot) && floor(slot) == slot && slot >= 1 && slot <= PILOT_SLOTS
                    ? uirep_slot_player((unsigned)slot)
                    : NULL;
    if (!player || !read_local(player + UIREP_ID, &id, 8) || !id) {
        p_lua_pushnil(L);
        return 1;
    }
    int n = snprintf(text, sizeof(text), "%llu", (unsigned long long)id);
    p_lua_pushlstring(L, text, (size_t)n);
    return 1;
}

/* Older gates cannot take alert and pilot clicks. Report support before a client sends one. */
static int lua_ui_inventory_kinds(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? (double)UIINV_KINDS : 0.0);
    return 1;
}

/* ---- Status ---- */

/* gate.ui_inventory_status(): the status row. */
static int lua_ui_inventory_status(lua_State *L) {
    char text[160];
    int n = uiinv_status(text, sizeof(text));
    if (!accept_ui() || n <= 0 || (size_t)n >= sizeof(text)) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, text, (size_t)n);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/inventory/ui_inventory/rust_check.h"
#endif
#else
#include "players/inventory/ui_inventory/rust_lua.h"
#endif
