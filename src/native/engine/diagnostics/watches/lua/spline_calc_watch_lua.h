/* Spline phase, Lua surface: gate.spline_phase(1) arms the phase; gate.spline_calc_watch and
 * gate.route_queue_watch arm its two row watches; gate.spline_calc_delay is for tests only.
 * Each arms on the UI thread before the first admitted frame.
 * Turn on: native_gate_spline_phase, on in every session. The rows and the test delay are off by default.
 * Modules: determinism/flight/spline_phase.h (the phase), diagnostics/watches/spline_calc_watch.h.
 * History: docs/native/history/spline_calc_watch.md */

/* ---- The watch ---- */

/* spline_calc_watch(from, to): SPLINE_CALC rows, when the spline route calculator runs relative to the
 * gated frames. */
static int lua_spline_calc_watch(lua_State *L) {
    const int ok = scw_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2));
    if (ok) {
        scw_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- The phase ---- */

/* spline_phase(1): the spline route calculator runs at the frame's phase points only, on every client. */
static int lua_spline_phase(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && scw_phase_arm());
    return 1;
}

/* ---- The route queue watch ---- */

/* route_queue_watch(from, to): ROUTE_QUEUE rows, what each phase point drains; needs the phase. */
static int lua_route_queue_watch(lua_State *L) {
    const int ok = rqw_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2));
    if (ok) {
        scw_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Test delay and status ---- */

/* spline_calc_delay(ms), tests only: the calculator's worker sleeps ms at every job, a starved worker on
 * one client. */
static int lua_spline_calc_delay(lua_State *L) {
    p_lua_pushnumber(L, scw_delay_arm(p_lua_tonumber(L, 1)));
    return 1;
}
static int lua_spline_calc_watch_status(lua_State *L) {
    char out[640];
    int n = accept_ui() ? scw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
