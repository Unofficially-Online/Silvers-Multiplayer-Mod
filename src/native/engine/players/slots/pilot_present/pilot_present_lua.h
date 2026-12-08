/* Pilot present, Lua surface (players/slots/pilot_present.h): arming the presentation, its walking HUD and
 * cameras and its sound parts, their pause and resume around the probe's frame, and the PLAYER_SOUND row.
 * Turn on: native_gate_pilot_present = true and the sound parts' switches (session defaults).
 * History: docs/native/history/pilot_present.md */

/* ---- Presentation and its sound ---- */

/* gate.pilot_present(hud): this client presents its own stock slot as the player; hud 1: the UI anchor moves
 * too, 0: camera and UI only. After gate.pilot_stock; on slot 1's client it only records that (X4 presents
 * slot 1 itself). 1, or 0 and the reason. */
static int lua_pilot_present(lua_State *L) {
    double hud = p_lua_tonumber(L, 1);
    pstk_arm_refuse("arguments");
    if (hud != 0 && hud != 1) {
        p_lua_pushnumber(L, 0);
        p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
        return 2;
    }
    pstk_arm_refuse("thread");
    int ok = accept_ui() && pres_arm((int)hud);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, pstk_arm_why, strlen(pstk_arm_why));
    return 2;
}
/* gate.pilot_present_walk_hud(on) (native_gate_pilot_present_walk_hud): this client's own slot shows no
 * controlled ship while it walks, so the cockpit HUD and the radar go as after X4's own stand-up. 1 = set. */
static int lua_pilot_present_walk_hud(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok) {
        pres_walk_hud = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.pilot_present_walk_camera(on) (native_gate_pilot_present_walk_camera): while this client's own slot
 * walks, the camera in the presentation scope has no camera chain, as after X4's own stand-up
 * (players/camera/pilot_walk_camera.h). Before gate.pilot_present; 1 = set (on: the pins hold). */
static int lua_pilot_present_walk_camera(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = pwcam_asked == (int)on; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0 && stats.slot >= 2) {
        ok = pwcam_pins(); /* client 1 presents as X4 does: nothing to take off */
    }
    if (ok) {
        pwcam_asked = (int)on;
        pwcam_on = (int)on && stats.slot >= 2;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.pilot_present_seat_camera(on) (native_gate_pilot_present_seat_camera): while this client's own slot
 * sits and the eye presents its seat, the camera in the presentation scope has no head link on its chain
 * (players/camera/pilot_walk_camera.h). Before gate.pilot_present; 1 = set (on: the pins hold). */
static int lua_pilot_present_seat_camera(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = pwcam_seat_asked == (int)on; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0 && stats.slot >= 2) {
        ok = pwcam_pins(); /* client 1 presents as X4 does: nothing to take off */
    }
    if (ok) {
        pwcam_seat_asked = (int)on;
        pwcam_seat_on = (int)on && stats.slot >= 2;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.pilot_present_sound(on) (native_gate_pilot_present_sound): on client k X4's sound update runs in the
 * presentation scope. Before gate.pilot_present; 1 = set (on: the update, the listener routine and the vtable
 * entry as pinned). */
static int lua_pilot_present_sound(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = pres_sound == (int)on; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0) {
        ok = pres_sound_pins();
    }
    if (ok) {
        pres_sound = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.sound_source(on) (native_gate_sound_source): on client k a sound whose emitter is its own slot's
 * player (or held by it) starts at X4's own player. Before gate.pilot_present; 1 = set. */
static int lua_sound_source(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = pres_source == (int)on; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0) {
        ok = pres_source_pins();
    }
    if (ok) {
        pres_source = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.sound_play_scope(on) (native_gate_sound_play_scope): on client k a positional voice that starts
 * outside the presentation scope plays first in X4's sound update, in the scope. Before gate.pilot_present; 1
 * = set (on: the start, the play, the voice update and its loop as pinned). */
static int lua_sound_play_scope(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = pres_play == (int)on; /* an identical rerun after a UI reload */
    } else if (ok && on == 1.0) {
        ok = pres_play_pins();
    }
    if (ok) {
        pres_play = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.ship_sound_context(on) (native_gate_ship_sound_context): on client k the ship its slot's player is in
 * has its own sounds. Before gate.pilot_present; 1 = set. */
static int lua_ship_sound_context(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok && pres_armed) {
        ok = psctx == (int)on;
    } else if (ok && on == 1.0) {
        ok = psctx_pins();
    }
    if (ok) {
        psctx = (int)on;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.pilot_present_diff(): once after the start, what a presence set on a ship (PILOT_PRESENT_DIFF). */
static int lua_pilot_present_diff(lua_State *L) {
    const char *text = accept_ui() ? pres_diff_take() : NULL;
    if (text) {
        p_lua_pushlstring(L, text, strlen(text));
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.pilot_present_pause() / resume(): the probe's own frame runs as the canonical player; resume answers 1
 * when the scope is open again (a scripted click inside the probe's frame pauses after it). */
static int lua_pilot_present_pause(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && pres_pause());
    return 1;
}
static int lua_pilot_present_resume(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && pres_resume());
    return 1;
}
/* gate.player_sound_status(): the player sound package in one row (PLAYER_SOUND): the sound's entry and
 * source, the computer's forward, the tick check's why. */
static int lua_player_sound_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = snprintf(out, sizeof(out), "why=%s installed=%d", psnd_why, psnd_installed());
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = pres_sound_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = pres_source_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = pvehk_computer_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = pres_play_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = psctx_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        const int more = sopen_status(out + n, sizeof(out) - (size_t)n);
        n = more ? n + more : 0;
    }
    if (n > 0 && (size_t)n + 24 < sizeof(out)) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, " context_why=%s", psctx_check_why);
    }
    n = srow_done("player_sound_status", out, sizeof(out), n);
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
