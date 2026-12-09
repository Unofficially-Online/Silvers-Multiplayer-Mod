/* Player settings, Lua surface: the gate.player_settings* methods; player_settings.h does the work.
 * The probe arms it; the UI replay's faction family (native_gate_ui_replay_core.lua) feeds and reads it.
 * No switch of its own: player_settings.h's native_gate_player_settings_per_slot (on in every session).
 * History: docs/native/history/player_settings.md */

#ifndef X4MP_RUST_PLAYER_SETTINGS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points: gate.* methods on the UI thread. Callers in tools/dev/: the probe is native_gate_probe.lua,
 * the replay core native_gate_ui_replay_core.lua.
 *   gate.player_settings_pins()        the probe, at arming with the other pins
 *   gate.player_settings()             the probe, at arming after gate.ui_faction
 *   gate.player_settings_faction(id)   the replay core, when this client's slot faction changes
 *   gate.player_settings_state()       the replay core, every frame: PLAYER_SETTINGS_STATE
 *   gate.player_settings_status()      the replay core, every status tick: PLAYER_SETTINGS_STATUS
 *   gate.player_settings_themes(slot)  the replay core, the spawn check of slot k's themes */

/* ---- Lua surface ---- */

/* gate.player_settings_pins(): 1, or 0 and the first pinned function that differs. */
static int lua_player_settings_pins(lua_State *L) {
    char why[48];
    int ok = accept_ui() && pss_pins();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    snprintf(why, sizeof(why), "pins_player_settings:%x", pin_failed_rva);
    p_lua_pushlstring(L, why, strlen(why));
    return 2;
}
/* gate.player_settings(): 1 and the number of patched entries, or 0 and why. */
static int lua_player_settings(lua_State *L) {
    int ok = accept_ui() && pss_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        p_lua_pushnumber(L, (double)PSS_HOOKS);
        return 2;
    }
    p_lua_pushlstring(L, pss_arm_why, strlen(pss_arm_why));
    return 2;
}
/* gate.player_settings_faction(id): this client's slot faction, the owner of its ship.
 * The menus show it as "player". */
static int lua_player_settings_faction(lua_State *L) {
    size_t n = 0;
    const char *id = p_lua_tolstring(L, 1, &n);
    int ok = 0;
    if (accept_ui() && pss_armed && id && n <= PSS_ID_MAX && !memchr(id, 0, n)) {
        memcpy(pss_own_id, id, n);
        pss_own_id[n] = 0;
        ok = 1;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.player_settings_state() and gate.player_settings_status(): readable rows, nil when off. */
static int lua_player_settings_state(lua_State *L) {
    char out[1536];
    int n = accept_ui() && pss_armed ? pss_state_text(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_player_settings_status(lua_State *L) {
    char out[768];
    int n = accept_ui() && pss_armed ? pss_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.player_settings_themes(slot): slot k's paint and clothing theme IDs, '' for none, nil when off.
 * Slot 1 answers X4's own player's themes. */
static int lua_player_settings_themes(lua_State *L) {
    double slot = p_lua_tonumber(L, 1);
    char paint[PSS_ID_MAX], cloth[PSS_ID_MAX];
    if (!accept_ui() || !pss_armed || !isfinite(slot) || floor(slot) != slot || slot < 1 ||
        slot > PILOT_SLOTS) {
        p_lua_pushnil(L);
        return 1;
    }
    pss_themes_of((unsigned)slot, paint, cloth, sizeof(paint));
    p_lua_pushlstring(L, paint, strlen(paint));
    p_lua_pushlstring(L, cloth, strlen(cloth));
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/menus/player_settings/rust_check.h"
#endif
#else
#include "presentation/ui/menus/player_settings/rust_lua.h"
#endif
