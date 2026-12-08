/* Body watch, Lua surface: gate.body_watch(saved ID, which, first, last) configures it;
 * gate.body_watch_row(i) and gate.body_watch_status() read it.
 * Turn on: native_gate_body_watch = {saved ID, record, first, last}, off; needs native_gate_physics_trace.
 * Module: diagnostics/watches/body_watch_win.h. History: docs/native/history/body_watch_win.md */

/* ---- Configuration ---- */

/* body_watch(saved ID as 16 hex digits, which, first, last). */
static int lua_body_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    const double which = p_lua_tonumber(L, 2), first = p_lua_tonumber(L, 3), last = p_lua_tonumber(L, 4);
    uint64_t id = 0;
    int ok = accept_ui() && text && length == 16 && isfinite(which) && floor(which) == which && which >= 0 &&
             which <= 2 && isfinite(first) && isfinite(last) && first >= 1 && floor(first) == first &&
             floor(last) == last && last <= 1e9;
    for (size_t i = 0; ok && i < 16; i++) {
        const char c = text[i];
        ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        id = id * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    p_lua_pushnumber(L, ok && bdw_configure(id, (unsigned)which, (uint64_t)first, (uint64_t)last));
    return 1;
}

/* ---- Rows and status ---- */

static int lua_body_watch_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    char out[320];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && floor(index) == index) {
        n = bdw_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_body_watch_status(lua_State *L) {
    char out[256];
    const int n = accept_ui() ? bdw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
