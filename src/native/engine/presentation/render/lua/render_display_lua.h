/* Render display, Lua surface: the probe's arming and status calls of the display-only render modules.
 * render_display (camera, motion, clock, wide, rows), render_radar, render_shots, render_ahead,
 * render_frames' pacing, render_smooth, and one outside this folder: diagnostics/watches/crowd_watch.
 * Turn on: through each module's switch; the probe calls these before the start and reads their rows.
 * History: docs/native/history/render_display.md */

/* Entry points: every function below, called by tools/dev/native_gate_probe.lua on the UI thread
 * (render_ahead's switch also by the chat's '/ahead on|off'). Each section names its module. */

/* ---- render_display: gate.render_camera, _motion, _display_rows, _display_status, _display_row ---- */

static int lua_render_mode(lua_State *L, int camera) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, rdisp_arm(camera, rdisp_mode_of(mode, length), used));
    return 1;
}
static int lua_render_camera(lua_State *L) {
    return lua_render_mode(L, 1);
}
static int lua_render_motion(lua_State *L) {
    return lua_render_mode(L, 0);
}
static int lua_render_display_rows(lua_State *L) {
    int ok = rdisp_armed && (!used || rdisp_rows_on);
    if (ok) {
        rdisp_rows_on = 1;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_render_display_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("render_display_status", out, sizeof(out),
                      accept_ui() ? rdisp_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* The row at the cursor (or the oldest kept) and the next cursor; nil when there is none yet. */
static int lua_render_display_row(lua_State *L) {
    char out[256];
    double cursor = p_lua_tonumber(L, 1);
    uint64_t next = 0;
    int n = accept_ui() && isfinite(cursor) && cursor >= 0 && floor(cursor) == cursor
                    ? rdisp_row_text((uint64_t)cursor, out, sizeof(out), &next)
                    : 0;
    if (!n) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    p_lua_pushnumber(L, (double)next);
    return 2;
}
/* gate.render_clock(mode) 'gap' | 'steady': render_display's display clock. */
static int lua_render_clock(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, rdisp_clock_arm(rdisp_clock_of(mode, length), used));
    return 1;
}
/* gate.render_wide(on), gate.render_wide_status(): stage 3 beyond the camera's zone. */
static int lua_render_wide(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && rdisp_wide_arm((int)on, used));
    return 1;
}
static int lua_render_wide_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("render_wide_status", out, sizeof(out),
                      accept_ui() ? rdisp_wide_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- render_radar: gate.render_radar(mode) 'rotate' | 'observe', gate.render_radar_status() ---- */

static int lua_render_radar(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, rradar_arm(rradar_mode_of(mode, length), used));
    return 1;
}
static int lua_render_radar_status(lua_State *L) {
    char out[1600];
    out[0] = 0;
    int n = srow_done("render_radar_status", out, sizeof(out),
                      accept_ui() ? rradar_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- render_shots and render_ahead: gate.render_shots(mode) 'lead' | 'motion' | 'probe' ---- */

static int lua_render_shots(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, rshot_arm(rshot_mode_of(mode, length), used));
    return 1;
}
/* gate.render_shots_bend(0|1): shots at the own ship meet it where it is drawn; before gate.render_shots. */
static int lua_render_shots_bend(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && rshot_bend_set((int)on, used));
    return 1;
}
/* gate.render_ahead(10 | 11): armed, off or on, before the first tick; (0 | 1): the player's switch; (-1): as
 * it is. 1 on, 0 off, nil: not armed. */
static int lua_render_ahead(lua_State *L) {
    const double v = p_lua_tonumber(L, 1);
    if (!accept_ui() || ((v == 10 || v == 11) && !rahead_arm(v == 11)) || !rahead_armed) {
        p_lua_pushnil(L);
        return 1;
    }
    if (v == 0 || v == 1) {
        rahead_on = v == 1;
    }
    p_lua_pushnumber(L, rahead_on);
    return 1;
}
static int lua_render_shots_status(lua_State *L) {
    char out[3200];
    out[0] = 0;
    int n = accept_ui() ? rshot_status(out, 2600u) : 0;
    if (n > 0 && rahead_armed) {
        n += rahead_status(out + n, sizeof(out) - (size_t)n);
    }
    n = srow_done("render_shots_status", out, sizeof(out), n);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- render_frames' pacing ---- */

/* gate.render_pacing(mode[, background fps[, display Hz]]) 'even' | 'classic' | 'frames' | 'front': how the
 * extra frames are placed and capped. background: the cap while the window is not in front (0: the gate's);
 * display: a test's display (0: the real one). */
static int lua_render_pacing(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    const double background = p_lua_tonumber(L, 2), display = p_lua_tonumber(L, 3);
    const int m = !mode                                        ? -1
                  : length == 4 && !memcmp(mode, "even", 4)    ? RF_PACING_EVEN
                  : length == 7 && !memcmp(mode, "classic", 7) ? RF_PACING_CLASSIC
                  : length == 6 && !memcmp(mode, "frames", 6)  ? RF_PACING_FRAMES
                  : length == 5 && !memcmp(mode, "front", 5)   ? RF_PACING_FRONT
                                                               : -1;
    p_lua_pushnumber(L, m >= 0 && rf_pacing_arm(m, background, display, used));
    return 1;
}

/* ---- render_smooth (a diagnostic, reads only): gate.render_smooth(on), _status(part) ---- */

static int lua_render_smooth(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && rsm_arm((int)on));
    return 1;
}
static int lua_render_smooth_status(lua_State *L) {
    char out[1024];
    const double part = p_lua_tonumber(L, 1);
    out[0] = 0;
    int n = srow_done("render_smooth_status", out, sizeof(out),
                      accept_ui() && part >= 0 && part <= RSM_CATS && floor(part) == part
                              ? rsm_status(out, sizeof(out), (unsigned)part)
                              : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- diagnostics/watches/crowd_watch (reads only): gate.crowd_watch(on), gate.crowd_watch_status() ---- */

static int lua_crowd_watch(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (on == 0 || on == 1) && cwatch_arm((int)on));
    return 1; /* armed before the boot: no UI thread yet (as render_smooth) */
}
static int lua_crowd_watch_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("crowd_watch_status", out, sizeof(out),
                      accept_ui() ? cwatch_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- render_foot: gate.render_foot(mode) 'move' | 'observe', _rows, _figure, _status, _row ---- */

static int lua_render_foot(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, rfoot_arm(rfoot_mode_of(mode, length), used));
    return 1;
}
static int lua_render_foot_rows(lua_State *L) {
    p_lua_pushnumber(L, rfoot_rows_arm(used));
    return 1;
}
static int lua_render_foot_figure(lua_State *L) {
    double slot = p_lua_tonumber(L, 1), id = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, accept_ui() && isfinite(slot) && floor(slot) == slot && slot >= 1 &&
                                slot <= PILOT_SLOTS && isfinite(id) && id >= 0 && id < 9007199254740992.0 &&
                                floor(id) == id && rfoot_figure((unsigned)slot, (uint64_t)id));
    return 1;
}
static int lua_render_foot_status(lua_State *L) {
    char out[1600];
    out[0] = 0;
    int n = srow_done("render_foot_status", out, sizeof(out),
                      accept_ui() ? rfoot_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_render_foot_row(lua_State *L) {
    char out[768];
    double cursor = p_lua_tonumber(L, 1);
    uint64_t next = 0;
    int n = accept_ui() && isfinite(cursor) && cursor >= 0 && floor(cursor) == cursor
                    ? rfoot_row_text((uint64_t)cursor, out, sizeof(out), &next)
                    : 0;
    if (!n) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    p_lua_pushnumber(L, (double)next);
    return 2;
}
