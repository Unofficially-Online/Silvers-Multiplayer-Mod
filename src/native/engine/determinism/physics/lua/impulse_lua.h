/* Impulse (Lua): gate.impulse_diag(from, to), gate.impulse_status() and gate.impulse(actor, i)
 * (determinism/physics/impulse.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/impulse.md */

/* ---- Arming and status ---- */

/* The IMPULSE rows of ticks from..to; UI thread, before the first admitted frame. */
static int lua_impulse_diag(lua_State *L) {
    p_lua_pushnumber(L, wai_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2)));
    return 1;
}
static int lua_impulse_status(lua_State *L) {
    char out[300];
    int n = accept_ui() ? wai_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Rows ---- */

/* i 0: the count of this tick's recorded calls; 1..: one call as text. */
static int lua_impulse(lua_State *L) {
    const double actor = p_lua_tonumber(L, 1), ordinal = p_lua_tonumber(L, 2);
    char out[1024];
    if (!accept_ui() || !wai_installed || !isfinite(actor) || floor(actor) != actor || actor < 1 ||
        actor > WAI_ACTORS || !isfinite(ordinal) || floor(ordinal) != ordinal || ordinal < 0 ||
        ordinal > WAI_MAX) {
        p_lua_pushnil(L);
        return 1;
    }
    const wai_trace *trace = &wai_traces[(unsigned)actor - 1];
    if (ordinal == 0) {
        p_lua_pushnumber(L, trace->tick == stats.issued ? trace->count : 0);
        return 1;
    }
    const int n = wai_text((unsigned)actor, (unsigned)ordinal, out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
