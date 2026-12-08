/* Health watch, Lua surface: gate.health_watch(i, first, last[, exec]) configures it, gate.health_watch_tick
 * moves it each tick; gate.health_watch_row(i) and gate.health_watch_status() read it.
 * Turn on: no switch; these calls are the only way in.
 * Module: diagnostics/watches/health_watch_win.h. History: docs/native/history/health_watch_win.md */

/* ---- Configuration ---- */

/* health_watch(i, first, last[, exec]): world hash watch i's hull and shield writes; with exec (a 9.00 RVA),
 * an execute trap there for that object, and its hull writes. */
static int lua_health_watch(lua_State *L) {
    const double index = p_lua_tonumber(L, 1), first = p_lua_tonumber(L, 2), last = p_lua_tonumber(L, 3),
                 exec = p_lua_tonumber(L, 4);
    const int ok = accept_ui() && isfinite(index) && floor(index) == index && index >= 1 && index <= 64 &&
                   isfinite(first) && isfinite(last) && first >= 1 && floor(first) == first &&
                   floor(last) == last && last <= 1e9 && isfinite(exec) && exec >= 0 && exec < 0x6fa9000 &&
                   floor(exec) == exec;
    p_lua_pushnumber(
            L, ok && hlw_configure((unsigned)index - 1, (uint64_t)first, (uint64_t)last, (uint32_t)exec));
    return 1;
}

/* ---- Ticks, rows and status ---- */

static int lua_health_watch_tick(lua_State *L) {
    const double tick = p_lua_tonumber(L, 1);
    if (accept_ui() && isfinite(tick) && tick >= 0 && floor(tick) == tick) {
        hlw_tick((uint64_t)tick);
    }
    char out[256];
    const int n = hlw_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_health_watch_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && floor(index) == index) {
        n = hlw_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_health_watch_status(lua_State *L) {
    char out[256];
    const int n = accept_ui() ? hlw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
