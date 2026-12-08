/* Nav refresh hook, Lua surface: the local hold (gate.nav_local_hold, its rows and status), the store counts
 * (gate.nav_stores) and the watch (gate.nav_refresh_watch, its window, owner and status).
 * Each arms on the UI thread before the first admitted frame.
 * Turn on: the hold is native_gate_nav_local_hold, on in every session. The watch and stores are off.
 * Modules: determinism/navigation/nav_local_hold.h (the hold), diagnostics/watches/nav_refresh_watch.h.
 * History: docs/native/history/nav_refresh_watch.md */

/* ---- The watch ---- */

/* nav_refresh_watch(from, to): NAV_REFRESH rows, which thread refreshes a navigation controller first. */
static int lua_nav_refresh_watch(lua_State *L) {
    const int ok = nrw_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2));
    if (ok) {
        nrw_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- The local hold ---- */

/* nav_local_hold(1): a refresh asked by this client's own view does not run (NAV_LOCAL_HOLD).
 * nav_local_hold_rows(): its rows since the last call, with the stack of each new reader, one a line, for
 * the probe's log; nil when there are none. */
static int lua_nav_local_hold(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && nlh_arm());
    return 1;
}
static int lua_nav_local_hold_rows(lua_State *L) {
    static char out[sizeof(nlh_text)];
    const size_t n = accept_ui() ? nlh_take_rows(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_nav_local_hold_status(lua_State *L) {
    char out[400];
    out[0] = 0;
    int n = srow_done("nav_local_hold_status", out, sizeof(out),
                      accept_ui() ? nlh_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- The store counts ---- */

/* nav_stores(mask): NAV_STORES counts (1), their batched split (2), the store owner (4: only the walk's
 * thread stores a navigation refresh). nav_stores_status(): the summary. nav_stores_rows(tick): one
 * NAV_STORES_THREAD line per thread that asked, for the probe's log; nil when there are none. */
static int lua_nav_stores(lua_State *L) {
    const double m = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, m >= 1 && m <= 7 && floor(m) == m && nst_arm((unsigned)m));
    return 1;
}
static int lua_nav_stores_status(lua_State *L) {
    char out[300];
    out[0] = 0;
    int n = srow_done("nav_stores_status", out, sizeof(out), accept_ui() ? nst_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_nav_stores_rows(lua_State *L) {
    static char out[NST_THREADS * 360];
    const double t = p_lua_tonumber(L, 1);
    const size_t n = accept_ui() && t >= 0 ? nst_rows(out, sizeof(out), (uint64_t)t) : 0;
    if (n) {
        p_lua_pushlstring(L, out, n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- The watch's window, owner and status ---- */

static int lua_nav_refresh_watch_window(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && nrw_window(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2)));
    return 1;
}
/* nav_refresh_watch_owner(id): the rows only for that runtime ID's controller, with the stack; 0: every
 * controller. */
static int lua_nav_refresh_watch_owner(lua_State *L) {
    const double id = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && isfinite(id) && id >= 0 && id < 9007199254740992.0 && floor(id) == id;
    if (ok) {
        nrw_owner_only = (uint64_t)id;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_nav_refresh_watch_status(lua_State *L) {
    char out[400];
    int n = accept_ui() ? nrw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
