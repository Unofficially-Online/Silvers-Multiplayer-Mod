/* Character play, Lua surface: arming, the rules, the status and the rows.
 * The probe arms presentation/render/character_play.h, sets its rules and reads its rows.
 * Turn on: native_gate_character_play = 'sync' (on in every session; with _keep, _near and _near_activation).
 * History: docs/native/history/character_play.md */

#ifndef X4MP_RUST_CHARACTER_PLAY /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread; each setter answers 1 when set).
 *   lua_character_play(mode)                   'observe' or 'sync'; 1 armed
 *   lua_character_keep(on)                     native_gate_character_keep
 *   lua_character_near(level)                  native_gate_character_near
 *   lua_character_near_activation(level)       native_gate_character_near_activation
 *   lua_character_play_noload(on)              native_gate_character_play_noload (a measurement)
 *   lua_character_view_loads(on)               native_gate_character_view_loads (an A/B switch): 1 the
 *                                              client-local lookups load again, 0 they pass (the default)
 *   lua_character_play_status()                the CHARACTER_PLAY row
 *   lua_character_play_row(i)                  CHARACTER_PLAY_ROW i, nil past the last */

/* ---- Arming and rules ---- */

static int lua_character_play(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 7 && !memcmp(mode, "observe", 7) ? CPLAY_OBSERVE
            : mode && length == 4 && !memcmp(mode, "sync", 4)  ? CPLAY_SYNC
                                                               : CPLAY_OFF;
    p_lua_pushnumber(L, m != CPLAY_OFF && cplay_arm(m));
    return 1;
}
static int lua_character_keep(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && cplay_keep(on != 0.0));
    return 1;
}
static int lua_character_near(lua_State *L) {
    double level = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && cplay_near_set(level));
    return 1;
}
static int lua_character_near_activation(lua_State *L) {
    double level = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && cplay_near_activation_set(level));
    return 1;
}
static int lua_character_play_noload(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    cplay_noload = accept_ui() && on != 0.0;
    p_lua_pushnumber(L, accept_ui() ? 1 : 0);
    return 1;
}
static int lua_character_view_loads(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    if (accept_ui()) {
        cplay_view_pass = on == 0.0;
    }
    p_lua_pushnumber(L, accept_ui() ? 1 : 0);
    return 1;
}

/* ---- Rows ---- */

static int lua_character_play_status(lua_State *L) {
    char out[4096];
    out[0] = 0;
    int n = srow_done("character_play_status", out, sizeof(out),
                      accept_ui() ? cplay_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_character_play_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = cplay_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/character_play/rust_check.h"
#endif
#else
#include "presentation/render/character_play/rust_lua.h"
#endif
