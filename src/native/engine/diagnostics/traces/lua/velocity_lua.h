/* Velocity trace, Lua surface: gate.velocity(ship, n) is the VELOCITY row of the ship's n-th call this tick,
 * gate.velocity(ship, 0) their count.
 * Turn on: native_gate_velocity_diag (VELOCITY rows at the trace ticks).
 * Module: diagnostics/traces/velocity.h. History: docs/native/history/velocity.md */

/* ---- Rows ---- */

static int lua_velocity(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), ordinal = p_lua_tonumber(L, 2);
    if (!velocity_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) ||
        ordinal < 0 || ordinal > VELOCITY_MAX || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    velocity_trace *trace = &velocity_traces[(unsigned)actor - 1];
    unsigned count = trace->tick == stats.issued ? trace->count : 0;
    if (ordinal == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (ordinal > count) {
        p_lua_pushnil(L);
        return 1;
    }
    velocity_record *r = &trace->records[(unsigned)ordinal - 1];
    char out[512];
    int n = snprintf(out, sizeof(out),
                     "tick=%llu source=%llx time=%016llx input=", (unsigned long long)trace->tick,
                     (unsigned long long)r->source, (unsigned long long)r->time);
    for (unsigned i = 0; i < 8; i++) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, "%08x", r->input[i]);
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, " before=");
    for (unsigned i = 0; i < 8; i++) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, "%08x", r->before[i]);
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, " after=");
    for (unsigned i = 0; i < 8; i++) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, "%08x", r->after[i]);
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
