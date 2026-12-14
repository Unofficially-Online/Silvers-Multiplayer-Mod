/* Motion watch, Lua surface: gate.motion_watch(saved ID) and gate.motion_watch_zone(saved ID) add what it
 * watches, the option calls add row kinds, gate.motion_watch_frame(tick) runs once a frame, and the row and
 * status calls read it.
 * Turn on: native_gate_motion_watch = {saved IDs}, off by default; the other motion_watch switches add rows.
 * Module: diagnostics/watches/motion_watch.h. History: docs/native/history/motion_watch.md */

/* ---- Watched ships and zones ---- */

static int lua_motion_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t saved = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        char ch = text[i];
        unsigned v = ch >= '0' && ch <= '9'   ? (unsigned)(ch - '0')
                     : ch >= 'a' && ch <= 'f' ? (unsigned)(ch - 'a' + 10)
                                              : 16u;
        if (v > 15) {
            ok = 0;
        } else {
            saved = (saved << 4) | v;
        }
    }
    p_lua_pushnumber(L, ok && motion_watch_add(saved));
    return 1;
}
static int lua_motion_watch_zone(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t saved = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        char ch = text[i];
        unsigned v = ch >= '0' && ch <= '9'   ? (unsigned)(ch - '0')
                     : ch >= 'a' && ch <= 'f' ? (unsigned)(ch - 'a' + 10)
                                              : 16u;
        if (v > 15) {
            ok = 0;
        } else {
            saved = (saved << 4) | v;
        }
    }
    p_lua_pushnumber(L, ok && motion_watch_zone_add(saved));
    return 1;
}
static int lua_motion_watch_zone_xs(lua_State *L) {
    p_lua_pushnumber(L, motion_watch_zone_xs());
    return 1;
}

/* ---- Digests ---- */

static int lua_motion_watch_digest(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_watch_digest((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Doors and splines ---- */

static int lua_motion_watch_doors(lua_State *L) {
    p_lua_pushnumber(L, motion_door_arm());
    return 1;
}
static int lua_motion_watch_splines(lua_State *L) {
    p_lua_pushnumber(L, motion_spline_arm());
    return 1;
}
static int lua_motion_watch_spline_every(lua_State *L) {
    motion_spline_every = p_lua_tonumber(L, 1) != 0.0;
    p_lua_pushnumber(L, 1);
    return 1;
}
static int lua_motion_watch_spline_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[MOTION_SPLINE_ROW_CAP];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_spline_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_motion_watch_door_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_door_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Frames and rows ---- */

static int lua_motion_watch_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                motion_watch_frame((uint64_t)tick));
    return 1;
}
static int lua_motion_watch_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    /* A Steering ship's row carries up to four raw contacts and its model's raw bytes. */
    static char out[8192];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_watch_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Orders, targets, events and refreshes ---- */

static int lua_motion_watch_orders(lua_State *L) {
    p_lua_pushnumber(L, motion_order_arm());
    return 1;
}
static int lua_motion_watch_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_order_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_motion_watch_target_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_target_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_motion_watch_event_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_event_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_motion_watch_refresh_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = motion_refresh_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Status ---- */

static int lua_motion_watch_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? motion_watch_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
