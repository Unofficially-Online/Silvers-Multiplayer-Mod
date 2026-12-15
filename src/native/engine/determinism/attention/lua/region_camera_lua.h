/* Region camera (Lua): gate.region_camera(group) arms one group; gate.region_camera_standins, _frame,
 * _uncovered, the row cursors and _status follow. The quiet cells and field scan groups arm here too.
 * Module: determinism/attention/region_camera.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/region_camera.md */

#ifndef X4MP_RUST_REGION_CAMERA /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* region_camera(group): before the first admitted frame. A re-arm (the post-load UI reload) must ask for the
 * mode armed first. */
static int lua_region_camera(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    if (mode && length == 19 &&
        !memcmp(mode, "field_stores_reader", 19)) { /* region_reader: the pass as one view cache reader */
        const int armed = (rc_armed_groups & (1u << RC_FIELD_STORES)) != 0;
        if (armed) {
            rc_fs_reader = 1;
        }
        p_lua_pushnumber(L, armed);
        return 1;
    }
    /* 'quiet_cells' skips the entries X4 would leave as they are; 'quiet_cells_check' asks and compares. */
    if (mode && ((length == 11 && !memcmp(mode, "quiet_cells", 11)) ||
                 (length == 17 && !memcmp(mode, "quiet_cells_check", 17)))) {
        const int wanted = length == 11 ? QC_SKIP : QC_CHECK;
        if ((rc_armed_groups & (1u << RC_QUIET_CELLS)) && qc_mode != wanted) {
            p_lua_pushnumber(L, 0);
            return 1;
        }
        const int armed = rc_arm(RC_QUIET_CELLS);
        if (armed) {
            qc_mode = wanted;
        }
        p_lua_pushnumber(L, armed);
        return 1;
    }
    /* 'field_scan' skips; 'field_scan_check' compares only. */
    if (mode && ((length == 10 && !memcmp(mode, "field_scan", 10)) ||
                 (length == 16 && !memcmp(mode, "field_scan_check", 16)))) {
        const int wanted = length == 10 ? FSC_SKIP : FSC_CHECK;
        if ((rc_armed_groups & (1u << RC_FIELD_SCAN)) && fsc_mode != wanted) {
            p_lua_pushnumber(L, 0);
            return 1;
        }
        const int armed = rc_arm(RC_FIELD_SCAN);
        if (armed) {
            fsc_mode = wanted;
        }
        p_lua_pushnumber(L, armed);
        return 1;
    }
    int group = mode && length == 4 && !memcmp(mode, "view", 4)                     ? RC_REGION
                : mode && length == 3 && !memcmp(mode, "sim", 3)                    ? RC_REGION
                : mode && length == 6 && !memcmp(mode, "fields", 6)                 ? RC_FIELDS
                : mode && length == 7 && !memcmp(mode, "traffic", 7)                ? RC_TRAFFIC
                : mode && length == 7 && !memcmp(mode, "effects", 7)                ? RC_EFFECTS
                : mode && length == 11 && !memcmp(mode, "effect_rows", 11)          ? RC_EFFECT_ROWS
                : mode && length == 7 && !memcmp(mode, "highway", 7)                ? RC_HIGHWAY
                : mode && length == 6 && !memcmp(mode, "scenes", 6)                 ? RC_SCENES
                : mode && length == 7 && !memcmp(mode, "context", 7)                ? RC_CONTEXT
                : mode && length == 6 && !memcmp(mode, "policy", 6)                 ? RC_POLICY
                : mode && length == 13 && !memcmp(mode, "shape_refresh", 13)        ? RC_SHAPE_REFRESH
                : mode && length == 6 && !memcmp(mode, "mining", 6)                 ? RC_MINING
                : mode && length == 9 && !memcmp(mode, "xs_detail", 9)              ? RC_XS
                : mode && length == 12 && !memcmp(mode, "camera_probe", 12)         ? RC_PROBE
                : mode && length == 12 && !memcmp(mode, "highway_rows", 12)         ? RC_HIGHWAY_ROWS
                : mode && length == 13 && !memcmp(mode, "highway_speed", 13)        ? RC_HIGHWAY_SPEED
                : mode && length == 9 && !memcmp(mode, "sound_rng", 9)              ? RC_SOUND
                : mode && length == 11 && !memcmp(mode, "view_scenes", 11)          ? RC_VIEW_SCENES
                : mode && length == 10 && !memcmp(mode, "field_fill", 10)           ? RC_FIELD_FILL
                : mode && length == 16 && !memcmp(mode, "field_fill_block", 16)     ? RC_FIELD_FILL
                : mode && length == 16 && !memcmp(mode, "field_fill_views", 16)     ? RC_FIELD_FILL
                : mode && length == 12 && !memcmp(mode, "field_stores", 12)         ? RC_FIELD_STORES
                : mode && length == 12 && !memcmp(mode, "effect_views", 12)         ? RC_EFFECT_VIEWS
                : mode && length == 13 && !memcmp(mode, "traffic_views", 13)        ? RC_TRAFFIC_VIEWS
                : mode && length == 12 && !memcmp(mode, "traffic_rows", 12)         ? RC_TRAFFIC_ROWS
                : mode && length == 20 && !memcmp(mode, "traffic_pass_observe", 20) ? RC_TRAFFIC_PASS
                : mode && length == 17 && !memcmp(mode, "traffic_pass_view", 17)    ? RC_TRAFFIC_PASS
                                                                                    : -1;
    const int pass = group == RC_TRAFFIC_PASS ? (length == 17 ? TP_VIEW : TP_OBSERVE) : TP_OFF;
    /* 'view' writes from the pass alone: traffic_views first, so the render pass has no player views. */
    if ((pass == TP_VIEW && !(rc_armed_groups & (1u << RC_TRAFFIC_VIEWS))) ||
        (pass && tp_mode && tp_mode != pass)) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    /* 'sim' and 'views' are variants of their groups; a re-arm must ask for the variant armed first. */
    const int sim = group == RC_REGION && length == 3,
              views = group == RC_FIELD_FILL && length == 16 && mode[11] == 'v';
    if (group == RC_REGION && (rc_armed_groups & (1u << RC_REGION)) && sim != rc_rsim) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    if (group == RC_FIELD_FILL && (rc_armed_groups & (1u << RC_FIELD_FILL)) && views != rc_fill_views) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    int armed = group >= 0 && rc_arm(group);
    if (armed && group == RC_FIELD_FILL) {
        rc_fill_view = length == 10 || views;
        rc_fill_views = views;
    }
    if (armed && group == RC_REGION) {
        rc_rsim = sim;
    }
    if (armed && sim) {
        armed = rc_arm(
                RC_REGION_SIM); /* region_sim: the generation's cell zone sector from the live parents */
    }
    if (armed && pass) {
        tp_render_state.only = pass == TP_VIEW ? 1u : 0u;
        tp_mode = pass;
    }
    p_lua_pushnumber(L, armed);
    return 1;
}
/* region_camera_standins(n), before the first frame: the policy answers for n view points (2..VIEW_MAX). */
static int lua_region_camera_standins(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L,
                     isfinite(n) && n >= 2 && n <= VIEW_MAX && floor(n) == n && rc_standins_arm((unsigned)n));
    return 1;
}

/* ---- Every frame ---- */

/* The latched view points in no stand-in's sector, at the last frame. */
static int lua_region_camera_uncovered(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? rc_uncovered_now : 0);
    return 1;
}
/* region_camera_frame(tick): step slot 6, after the view points' latch. */
static int lua_region_camera_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                rc_frame((uint64_t)tick));
    return 1;
}

/* ---- Row cursors (diagnostic) ---- */

static int lua_region_camera_effect_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = rc_effect_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* policy_rows(ticks[, from]): rows for ticks 1..ticks, or from..from+ticks when from > 0 (nil reads 0). */
static int lua_region_camera_policy_rows(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1), from = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, isfinite(ticks) && ticks >= 1 && ticks <= 600 && floor(ticks) == ticks &&
                                isfinite(from) && from >= 0 && from < 9007199254740992.0 &&
                                floor(from) == from && rc_pick_rows_arm((unsigned)ticks, (uint64_t)from));
    return 1;
}
static int lua_region_camera_policy_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[192];
    int n = isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index
                    ? rc_pick_row((uint64_t)index, out, sizeof(out))
                    : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* highway_rows(ticks[, from]): HIGHWAY_PARAM rows for ticks from..from+ticks-1 (from absent or 0: 1). */
static int lua_region_camera_highway_rows(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1), from = p_lua_tonumber(L, 2);
    if (from == 0) {
        from = 1;
    }
    p_lua_pushnumber(L, isfinite(ticks) && isfinite(from) && ticks >= 1 && ticks <= 3600 &&
                                floor(ticks) == ticks && from >= 1 && from <= 1000000 &&
                                floor(from) == from && rc_hw_rows_arm((unsigned)ticks, (unsigned)from));
    return 1;
}
static int lua_region_camera_highway_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[320];
    int n = isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index
                    ? rc_hw_row((uint64_t)index, out, sizeof(out))
                    : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Status ---- */

static int lua_region_camera_status(lua_State *L) {
    char out[8192];
    out[0] = 0;
    int n = srow_done("region_camera_status", out, sizeof(out),
                      accept_ui() ? rc_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/region_camera/rust_check.h"
#endif
#else
#include "determinism/attention/region_camera/rust_lua.h"
#endif
