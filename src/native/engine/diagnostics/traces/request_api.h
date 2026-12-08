/* Request observer, Lua surface: the rows of the velocity request observer (diagnostics/traces/request.h).
 * Exports each observed velocity request and Agent scope as one row with labelled hex blocks.
 * Identity pointers are never exported; raw banks still hold X4 runtime references and padding (labelled so).
 * Turn on: native_gate_player_request_observer (diagnostic, off).
 * History: docs/native/history/request.md */

/* Entry points (tools/dev/native_gate_player.lua, through core/gate.c's method table; UI thread only).
 *   lua_player_request_enable   gate.player_request_enable(): install the observer, at tick 1
 *   lua_player_request_event    gate.player_request_event(n): the summary row (n = 0), else one request
 *   lua_player_request_scope    gate.player_request_scope(n, phase): one scope's snapshot (phase 0 or 1)
 * Included from players/player.h, where the player probe's Lua calls are. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_request_observer   diagnostic, off: the probe calls these only when it is set
 *   Status: gate.player_request_event(0), one row; tools/dev/native_request_evidence.py reads the rows. */

/* ---- Hex blocks ---- */

/* " name=<hex>" appended at out+n: the new length, -1 when it does not fit. */
static int request_hex(char *out, size_t capacity, int n, const char *name, const unsigned char *data,
                       unsigned size) {
    if (n < 0 || (size_t)n >= capacity) {
        return -1;
    }
    status_row row = status_continue(out + n, capacity - (size_t)n);
    status_key(&row, name);
    if (!status_has_room(&row, 2 * (size_t)size)) {
        return -1;
    }
    static const char hex[] = "0123456789abcdef";
    char *at = status_at(&row);
    for (unsigned i = 0; i < size; i++) {
        at[2 * i] = hex[data[i] >> 4];
        at[2 * i + 1] = hex[data[i] & 15];
    }
    at[2 * (size_t)size] = 0;
    status_counted(&row, (int)(2 * size));
    return n + status_length(&row);
}

/* ---- Rows ---- */

static int lua_player_request_enable(lua_State *L) {
    p_lua_pushnumber(L, request_install());
    return 1;
}
/* The summary row's fields. */
static void request_summary(status_row *row) {
    AcquireSRWLockExclusive(&request_admission_lock);
    LONG open = request_open, peak = request_peak, restore_open = request_restore_open;
    ReleaseSRWLockExclusive(&request_admission_lock);
    status_text(row, "schema", "2");
    status_int(row, "count", request_count);
    status_int(row, "scopes", request_scope_count);
    status_int(row, "failures", request_failures);
    status_int(row, "excluded", request_excluded);
    status_int(row, "open", open);
    status_int(row, "peak", peak);
    status_int(row, "restore_open", restore_open);
    status_int(row, "restored", request_restored);
    status_int(row, "active", request_installed);
    status_text(row, "early_coverage", "0");
    status_text(row, "generation_coverage", "0");
    status_text(row, "native_faction_coverage", "0");
    status_text(row, "raw_bank_runtime_refs", "1");
}
/* Request index's fields before its hex blocks. */
static void request_event_fields(status_row *row, unsigned index, const request_event *e) {
    status_uint(row, "index", index);
    status_u64(row, "tick", e->tick);
    status_uint(row, "actor", e->actor);
    status_hex64(row, "owner", e->owner);
    status_u64(row, "agent_ordinal", e->agent_ordinal);
    status_u64(row, "ordinal", e->ordinal);
    status_uint(row, "role", e->role);
    status_uint(row, "group", e->group);
    status_uint(row, "axis", e->axis);
    status_hex_u64_digits(row, "caller", e->caller, 8);
    status_hex64(row, "value", e->value);
    status_hex64(row, "epsilon", e->epsilon);
    status_uint(row, "valid", e->valid);
}
/* The summary row, or request n with nine hex blocks. */
static int lua_player_request_event(lua_State *L) {
    double requested = p_lua_tonumber(L, 1);
    char out[4096];
    int n;
    if (GetCurrentThreadId() != ui_thread || !request_enabled_tick || !isfinite(requested) || requested < 0 ||
        requested > REQUEST_CAPACITY || floor(requested) != requested) {
        p_lua_pushnil(L);
        return 1;
    }
    status_row row = status_begin(out, sizeof(out));
    if (!requested) {
        request_summary(&row);
        n = status_length(&row);
    } else {
        unsigned index = (unsigned)requested;
        request_event *e = &request_events[index - 1];
        if (index > (unsigned)request_count || !InterlockedCompareExchange(&e->ready, 1, 1)) {
            p_lua_pushnil(L);
            return 1;
        }
        request_event_fields(&row, index, e);
        n = status_length(&row);
        const unsigned char *blocks[] = {e->targets[0],  e->targets[1], e->dirty[0],
                                         e->dirty[1],    e->gains,      e->solver_state,
                                         e->model_state, e->params,     e->configuration};
        const unsigned sizes[] = {sizeof(e->targets[0]),  sizeof(e->targets[1]), sizeof(e->dirty[0]),
                                  sizeof(e->dirty[1]),    sizeof(e->gains),      sizeof(e->solver_state),
                                  sizeof(e->model_state), sizeof(e->params),     sizeof(e->configuration)};
        const char *names[] = {"before", "after", "dirty0", "dirty1",       "gains",
                               "solver", "model", "params", "configuration"};
        for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
            n = request_hex(out, sizeof(out), n, names[i], blocks[i], sizes[i]);
            if (n < 0) {
                p_lua_pushnil(L);
                return 1;
            }
        }
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
/* Scope index's fields in one phase, before its hex blocks. */
static void request_scope_fields(status_row *row, unsigned index, unsigned phase,
                                 const request_scope_event *e, const request_snapshot *s) {
    status_uint(row, "index", index);
    status_uint(row, "phase", phase);
    status_u64(row, "tick", e->tick);
    status_uint(row, "actor", e->actor);
    status_hex64(row, "owner", e->owner);
    status_u64(row, "ordinal", e->ordinal);
    status_uint(row, "role", e->role);
    status_uint(row, "valid", e->valid);
    status_uint(row, "requests", e->requests);
    status_uint(row, "other_requests", e->other_requests);
    status_hex_digits(row, "other_first_caller", e->other_first_caller, 8);
    status_uint(row, "model_same", e->model_same);
    status_uint(row, "solver_same", e->solver_same);
    status_uint(row, "read", s->read_bank);
    status_uint(row, "write", s->write_bank);
    status_uint(row, "model_present", s->model_present);
    status_hex_digits(row, "model_rva", s->model_rva, 8);
    status_uint(row, "solver_present", s->solver_present);
    status_uint(row, "main", s->queue_count[0]);
    status_uint(row, "main_capacity", s->queue_capacity[0]);
    status_uint(row, "pending", s->queue_count[1]);
    status_uint(row, "pending_capacity", s->queue_capacity[1]);
    status_uint(row, "unknown_refs", s->unknown_refs);
    status_uint(row, "resource_refs", s->resource_refs);
}
/* Scope n's snapshot before (phase 0) or after (1) the Agent update, with five hex blocks. */
static int lua_player_request_scope(lua_State *L) {
    double requested = p_lua_tonumber(L, 1), phase = p_lua_tonumber(L, 2);
    char out[16384];
    int n;
    if (GetCurrentThreadId() != ui_thread || !request_enabled_tick || !isfinite(requested) || requested < 1 ||
        requested > REQUEST_SCOPE_CAPACITY || floor(requested) != requested || (phase != 0 && phase != 1)) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned index = (unsigned)requested;
    request_scope_event *e = &request_scopes[index - 1];
    if (index > (unsigned)request_scope_count || !InterlockedCompareExchange(&e->ready, 1, 1)) {
        p_lua_pushnil(L);
        return 1;
    }
    request_snapshot *s = &e->state[(unsigned)phase];
    status_row row = status_begin(out, sizeof(out));
    request_scope_fields(&row, index, (unsigned)phase, e, s);
    n = status_length(&row);
    const unsigned char *blocks[] = {s->banks, s->params, s->model_state, s->queue[0], s->queue[1]};
    const unsigned sizes[] = {sizeof(s->banks), sizeof(s->params), sizeof(s->model_state),
                              s->queue_count[0] * 0x90, s->queue_count[1] * 0x90};
    const char *names[] = {"banks", "params", "model", "main_data", "pending_data"};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        n = request_hex(out, sizeof(out), n, names[i], blocks[i], sizes[i]);
        if (n < 0) {
            p_lua_pushnil(L);
            return 1;
        }
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
