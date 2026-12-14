/* Coverage, Lua surface: gate.coverage(N[, from]) arms the marks, gate.coverage_frame(tick) moves them each
 * frame, gate.coverage_status() and gate.coverage_row(i) read the result.
 * Turn on: native_gate_coverage = N ticks, at most 6000, with coverage.txt beside the gate (diagnostic, off).
 * Module: diagnostics/census/coverage.h. History: docs/native/history/coverage.md */

/* ---- The window ---- */

/* The marks go in at the start of tick win_cov_from (1 when absent), as linux/gate_coverage.h's lx_cov_from.
 * A later start lets the modules that hook function entries when the pilot window opens go first, so the
 * marks skip those entries. Ticks in the rows stay absolute; the window still ends after tick N, so
 * from <= N. */
static unsigned win_cov_from = 1;
static void win_cov_frame(uint64_t tick) {
    if (win_cov_from == 1) {
        cov_frame(tick);
        return;
    } /* the shared window */
    if (!cov_armed || cov_done) {
        return;
    }
    if (tick >= win_cov_from && !cov_open) {
        cov_mark();
    }
    if (tick > cov_ticks) {
        cov_unmark();
    }
}

/* ---- Arming ---- */

/* gate.coverage(N[, from]): a missing from (0) is tick 1. */
static int lua_coverage(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1);
    int ok = isfinite(ticks) && ticks >= 1 && ticks <= 6000 && floor(ticks) == ticks;
    double from = p_lua_tonumber(L, 2);
    if (from == 0) {
        from = 1;
    }
    if (ok && !(isfinite(from) && from >= 1 && from <= ticks && floor(from) == from)) {
        cov_stage = "from";
        ok = 0;
    }
    if (ok && cov_armed && (unsigned)from != win_cov_from) {
        ok = 0;
    }
    if (ok && !cov_armed && !cov_count && !cov_load()) {
        cov_stage = "list";
        ok = 0;
    }
    ok = ok && cov_arm((unsigned)ticks);
    if (ok) {
        win_cov_from = (unsigned)from;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Frames, status and rows ---- */

static int lua_coverage_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    if (accept_ui() && isfinite(tick) && tick >= 1 && floor(tick) == tick) {
        win_cov_frame((uint64_t)tick);
    }
    p_lua_pushnumber(L, 1);
    return 1;
}
static int lua_coverage_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? cov_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_coverage_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[128];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && floor(index) == index) {
        n = cov_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
