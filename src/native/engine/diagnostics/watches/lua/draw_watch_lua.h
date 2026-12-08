/* Draw watch, Lua surface: gate.draw_watch_add(saved ID) adds a ship; gate.draw_watch() and
 * gate.draw_watch_frame() arm the two modes; gate.draw_watch_frame_end() closes a frame; the status, row and
 * stray-row calls read it.
 * Turn on: native_gate_draw_watch = {saved IDs} or native_gate_draw_watch_frame = true, both off by default.
 * Module: diagnostics/watches/draw_watch.h. History: docs/native/history/draw_watch.md */

/* ---- Arming ---- */

static int lua_draw_watch_add(lua_State *L) {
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
    p_lua_pushnumber(L, ok && dw_add(saved));
    return 1;
}
static int lua_draw_watch(lua_State *L) {
    p_lua_pushnumber(L, dw_arm());
    return 1;
}
static int lua_draw_watch_frame(lua_State *L) {
    p_lua_pushnumber(L, dw_frame_arm());
    return 1;
}
static int lua_draw_watch_frame_end(lua_State *L) {
    (void)L;
    if (accept_ui()) {
        dw_frame_end();
    }
    return 0;
}

/* ---- Status and rows ---- */

static int lua_draw_watch_status(lua_State *L) {
    char out[600];
    int n = accept_ui() ? dw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_draw_watch_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = dw_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_draw_watch_stray(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = dw_stray_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
