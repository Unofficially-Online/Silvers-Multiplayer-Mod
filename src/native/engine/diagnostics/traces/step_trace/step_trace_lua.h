/* Step trace, Lua surface: gate.step_trace(id) adds a watched ship, gate.step_trace_arm(ticks) arms
 * the trace, gate.step_chain() adds the inner calls; gate.step_trace_status() and
 * gate.step_trace_row(i) read it.
 * Turn on: native_gate_step_trace = {saved IDs} and native_gate_step_trace_ticks = N (diagnostic, off).
 * Module: diagnostics/traces/step_trace.h. History: docs/native/history/step_trace.md */

/* ---- Arming ---- */

/* step_trace(id): a saved ID (16 hex digits) to trace. */
static int lua_step_trace(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t id = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        const char c = text[i];
        ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        id = id * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    p_lua_pushnumber(L, ok && st_watch(id));
    return 1;
}
static int lua_step_trace_arm(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(ticks) && ticks >= 1 && ticks <= ST_TICKS_MAX && floor(ticks) == ticks &&
                                st_arm((uint64_t)ticks));
    return 1;
}

/* ---- Status ---- */

static int lua_step_trace_status(lua_State *L) {
    char out[1280];
    int n = accept_ui() ? st_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Inner calls ---- */

/* step_chain(): FR8's hooks with the step trace (native_gate_step_chain), before step_trace_arm. */
static int lua_step_chain(lua_State *L) {
    p_lua_pushnumber(L, st_chain_want());
    return 1;
}

/* ---- Rows ---- */

static int lua_step_trace_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = st_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
