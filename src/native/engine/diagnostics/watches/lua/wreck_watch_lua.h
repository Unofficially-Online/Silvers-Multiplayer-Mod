/* Wreck watch, Lua surface: gate.wreck_watch() arms it after the motion watch, gate.wreck_watch_frame(tick)
 * runs once a frame; the row, write-row and status calls read it.
 * Turn on: native_gate_wreck_watch = true, off by default; needs native_gate_motion_watch (the ships).
 * Module: diagnostics/watches/wreck_watch.h. History: docs/native/history/wreck_watch.md */

/* ---- Arming and frames ---- */

static int lua_wreck_watch(lua_State *L) {
    p_lua_pushnumber(L, wreck_arm());
    return 1;
}
static int lua_wreck_watch_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                wreck_frame((uint64_t)tick));
    return 1;
}

/* ---- Rows and status ---- */

static int lua_wreck_watch_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = wreck_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_wreck_watch_write_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = wreck_write_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_wreck_watch_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? wreck_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
