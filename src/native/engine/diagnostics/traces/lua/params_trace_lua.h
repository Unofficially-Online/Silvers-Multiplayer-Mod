/* Params trace, Lua surface: gate.params(ship, n) is the PARAMS row of the ship's n-th call this step,
 * gate.params(ship, 0) their count.
 * Turn on: native_gate_params_diag (boot option bit 32768).
 * Module: diagnostics/traces/params_trace.h. History: docs/native/history/params_trace.md */

/* ---- Rows ---- */

static int lua_params(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), ordinal = p_lua_tonumber(L, 2);
    if (!params_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) ||
        ordinal < 0 || ordinal > PARAMS_TRACE_MAX || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    params_trace *trace = &params_traces[(unsigned)actor - 1];
    unsigned count = trace->tick == stats.issued ? trace->count : 0;
    if (ordinal == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (ordinal > count) {
        p_lua_pushnil(L);
        return 1;
    }
    params_record *r = &trace->records[(unsigned)ordinal - 1];
    char out[768];
    int n = snprintf(
            out, sizeof(out),
            "tick=%llu source=%llx destination=%d base=%u time=%016llx view=%u rng_before=%016llx rng_after=%016llx flags=%02x%02x%02x%02x values=",
            (unsigned long long)trace->tick, (unsigned long long)r->source, r->destination, r->base,
            (unsigned long long)r->time, r->view, (unsigned long long)r->rng_before,
            (unsigned long long)r->rng_after, r->flags[0], r->flags[1], r->flags[2], r->flags[3]);
    for (unsigned i = 0; i < 24; i++) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, "%08x", r->values[i]);
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
