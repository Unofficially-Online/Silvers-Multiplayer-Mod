/* World wait rows: Lua functions that arm the world wait trace and its RNG experiment, and read their rows.
 * One finished restore is exported as four WORLD_WAIT_EVENT rows (and one WORLD_WAIT_RNG row), in order.
 * Diagnostic: used only with native_gate_world_wait_manifest / native_gate_world_wait_rng_manifest (off).
 * Limits: UI thread only; rows are read once each, in sequence.
 * History: docs/native/history/world_wait_lua.md */

/* Entry points: Lua methods registered in core/gate.c, called by the probe on the UI thread.
 *   lua_world_wait_trace_config(text), lua_world_wait_rng_config(text)   before the load
 *   lua_world_wait_trace_status(), lua_world_wait_rng_status()           the status rows
 *   lua_world_wait_trace_row(n), lua_world_wait_rng_row(n)               row n; n = 0 asks how many are ready
 * Included from core/gate.c's Lua section, not from world_wait.h. Raw pointers and bytes in the rows are this
 * PC's; saved IDs and manifest values are the portable part. */

/* ---- Trace ---- */

#define WORLD_WAIT_ROW_CAP 2048u
#define WORLD_WAIT_ROWS 4u
static int lua_world_wait_trace_config(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, world_wait_configure(text, length));
    return 1;
}
static int lua_world_wait_trace_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_wait_started) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&world_wait_lock);
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "1");
    status_uint(&row, "capacity", WORLD_WAIT_MAX);
    status_uint(&row, "selected", world_wait_selected_count);
    status_u64(&row, "reserved", world_wait_count);
    status_uint(&row, "complete", world_wait_ready());
    status_uint(&row, "rows", world_wait_exported);
    status_u64(&row, "failures", world_wait_failures);
    status_u64(&row, "dropped", world_wait_dropped);
    status_u64(&row, "calls", world_wait_calls);
    status_u64(&row, "import_calls", world_wait_import_calls);
    status_u64(&row, "foreign_calls", world_wait_foreign_calls);
    status_u64(&row, "unknown", world_wait_unknown);
    status_uint(&row, "installed", world_wait_installed);
    status_uint(&row, "restored", !world_wait_installed);
    status_u64(&row, "open", world_wait_open);
    status_u64(&row, "peak", world_wait_peak);
    status_u64(&row, "restore_open", world_wait_restore_open);
    status_text(&row, "index_coverage", "0");
    ReleaseSRWLockShared(&world_wait_lock);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
/* Part 0 of a WORLD_WAIT_EVENT row: the wait as it was entered and left, its guard before, the xml selection. */
static void world_wait_format_entry(status_row *row, const world_wait_event *e, unsigned event) {
    const world_wait_guard *g = &e->before;
    const world_wait_selection empty = {0}, *s = e->selected && e->selected <= world_wait_selected_count
                                                         ? &world_wait_selected[e->selected - 1]
                                                         : &empty;
    status_word(row, "WORLD_WAIT_EVENT");
    status_uint(row, "event", event);
    status_text(row, "part", "0");
    status_uint(row, "selected", e->selected);
    status_uint(row, "errors", e->errors);
    status_u64(row, "enter", e->enter);
    status_u64(row, "leave", e->leave);
    status_uint(row, "result", e->result);
    status_u64(row, "tick", e->tick);
    status_uint(row, "boot", e->boot);
    status_uint(row, "thread", e->thread);
    status_uint(row, "ui", e->ui);
    status_hex_u64(row, "caller", e->caller >= (uintptr_t)image ? X4R(e->caller) : 0);
    status_hex64(row, "id", g->saved);
    status_text(row, "name", g->name[0] ? g->name : "-");
    status_uint(row, "version", g->version);
    status_uint(row, "since", g->since);
    status_uint(row, "xml_index", s->index);
    status_uint(row, "index_status", e->index_status);
    status_u64(row, "slot", g->slot);
    status_u64(row, "pc", g->pc);
    status_hex64(row, "time", g->time);
    status_hex64(row, "expected_time", s->time);
    status_hex64(row, "minimum", s->minimum);
    status_hex64(row, "maximum", s->maximum);
    status_hex64(row, "rng_before", e->rng_before);
    status_hex64(row, "rng_after", e->rng_after);
    status_hex64(row, "due_before", e->due_before);
    status_hex64(row, "due_after", e->due_after);
    status_hex(row, "flags_before", e->flags_before);
    status_hex(row, "flags_after", e->flags_after);
    status_hex(row, "reason_before", e->reason_before);
    status_hex(row, "reason_after", e->reason_after);
}
/* Parts 1 and 2: the guard's objects before (1) or after (2), and the world queue phase then. */
static void world_wait_format_guard(status_row *row, const world_wait_event *e, unsigned event,
                                    unsigned part) {
    const world_wait_guard *g = part == 1 ? &e->before : &e->after;
    const world_queue_phase_sample *p = part == 1 ? &e->phase_before : &e->phase_after;
    char expression[209], timeout[33];
    const char *digits = "0123456789abcdef";
    for (unsigned i = 0; i < 104; i++) {
        expression[i * 2] = digits[g->expression[i] >> 4];
        expression[i * 2 + 1] = digits[g->expression[i] & 15];
    }
    expression[208] = 0;
    for (unsigned i = 0; i < 16; i++) {
        timeout[i * 2] = digits[g->timeout[i] >> 4];
        timeout[i * 2 + 1] = digits[g->timeout[i] & 15];
    }
    timeout[32] = 0;
    status_word(row, "WORLD_WAIT_EVENT");
    status_uint(row, "event", event);
    status_uint(row, "part", part);
    status_hex_u64(row, "self", g->self);
    status_hex_u64(row, "exec", g->exec);
    status_hex_u64(row, "value", g->value);
    status_hex_u64(row, "context", g->context);
    status_hex_u64(row, "context_vtable", g->context_vtable);
    status_hex_u64(row, "lifetime", g->lifetime);
    status_hex_u64(row, "entity", g->entity);
    status_hex_u64(row, "runtime", g->runtime);
    status_hex_u64(row, "script", g->script);
    status_hex_u64(row, "program", g->program);
    status_hex_u64(row, "begin", g->begin);
    status_hex_u64(row, "end", g->end);
    status_hex_u64(row, "vtable", g->vtable);
    status_uint(row, "blocking", g->blocking);
    status_hex_u64(row, "listeners", g->listeners);
    status_text(row, "timeout", timeout);
    status_text(row, "expression", expression);
    status_uint(row, "phase_status", p->status);
    status_uint(row, "eligible", p->eligible);
    status_u64(row, "elapsed", p->elapsed);
    status_hex(row, "app_flags", p->app_flags);
    status_uint(row, "vbi_loading", p->vbi_loading);
    status_uint(row, "view", p->view);
    status_uint(row, "main", p->main);
    status_hex64(row, "tls_time", p->tls_time);
    status_hex64(row, "game", p->game);
    status_hex64(row, "real", p->real);
    status_hex64(row, "saved_time", p->saved);
    status_hex_u64(row, "table", p->table);
}
/* Part 3: the guard after. */
static void world_wait_format_after(status_row *row, const world_wait_event *e, unsigned event) {
    const world_wait_guard *g = &e->after;
    status_word(row, "WORLD_WAIT_EVENT");
    status_uint(row, "event", event);
    status_text(row, "part", "3");
    status_hex64(row, "id", g->saved);
    status_text(row, "name", g->name[0] ? g->name : "-");
    status_uint(row, "version", g->version);
    status_uint(row, "since", g->since);
    status_u64(row, "slot", g->slot);
    status_u64(row, "pc", g->pc);
    status_hex64(row, "time", g->time);
    status_hex(row, "tag", g->tag);
}
static int world_wait_format(const world_wait_event *e, unsigned event, unsigned part, char *out,
                             size_t capacity) {
    if (part > 3) {
        return -1;
    }
    status_row row = status_begin(out, capacity);
    if (part == 0) {
        world_wait_format_entry(&row, e, event);
    } else if (part == 1 || part == 2) {
        world_wait_format_guard(&row, e, event, part);
    } else {
        world_wait_format_after(&row, e, event);
    }
    return status_end_or_negative(&row);
}
static int lua_world_wait_trace_row(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    unsigned ready = world_wait_ready() * WORLD_WAIT_ROWS;
    if (GetCurrentThreadId() != ui_thread || !world_wait_started || !isfinite(value) || value < 0 ||
        floor(value) != value) {
        p_lua_pushnil(L);
        return 1;
    }
    if (value == 0) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (value > ready || value != world_wait_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned row = (unsigned)value - 1;
    char out[WORLD_WAIT_ROW_CAP];
    int n = world_wait_format(&world_wait_events[row / WORLD_WAIT_ROWS], row / WORLD_WAIT_ROWS + 1,
                              row % WORLD_WAIT_ROWS, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    ++world_wait_exported;
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}

/* ---- RNG experiment ---- */

static int lua_world_wait_rng_config(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, world_wait_rng_configure(text, length));
    return 1;
}
static int world_wait_rng_format(const world_wait_event *e, unsigned event, char *out, size_t capacity) {
    const world_wait_rng_selection empty = {0}, *r = e->selected && e->selected <= world_wait_selected_count
                                                             ? &world_wait_rng_selected[e->selected - 1]
                                                             : &empty;
    status_row row = status_begin(out, capacity);
    status_word(&row, "WORLD_WAIT_RNG");
    status_uint(&row, "event", event);
    status_uint(&row, "selected", e->selected);
    status_uint(&row, "configured", e->rng_configured);
    status_uint(&row, "applied", e->rng_applied);
    status_uint(&row, "refusal", e->rng_refusal);
    status_uint(&row, "restored", e->rng_restored);
    status_hex64(&row, "domain", r->policy == WWR_OBSERVE ? 0 : WORLD_WAIT_RNG_DOMAIN);
    status_uint(&row, "key_schema", r->policy == WWR_OBSERVE ? 0 : 1);
    status_hex64(&row, "script_hash", r->script_hash);
    status_hex64(&row, "time_hash", r->time_hash);
    status_hex64(&row, "seed", e->rng_seed);
    status_hex64(&row, "caller_before", e->rng_before);
    status_hex64(&row, "scoped_before", e->rng_scoped_before);
    status_hex64(&row, "scoped_after", e->rng_scoped_after);
    status_hex64(&row, "caller_restored", e->rng_caller_restored);
    status_u64(&row, "expected_slot", r->slot);
    status_u64(&row, "expected_pc", r->pc);
    status_uint(&row, "expected_since", r->since);
    if (world_wait_rng_schema == 2) {
        status_uint(&row, "policy", e->rng_policy);
        status_hex64(&row, "natural_after", e->rng_policy == WWR_OBSERVE ? e->rng_after : 0);
    }
    return status_end_or_negative(&row);
}
static int lua_world_wait_rng_row(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    unsigned ready = world_wait_ready();
    if (GetCurrentThreadId() != ui_thread || !world_wait_rng_started || !isfinite(value) || value < 0 ||
        floor(value) != value) {
        p_lua_pushnil(L);
        return 1;
    }
    if (value == 0) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (value > ready || value != world_wait_rng_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[WORLD_WAIT_ROW_CAP];
    int n = world_wait_rng_format(&world_wait_events[(unsigned)value - 1], (unsigned)value, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    ++world_wait_rng_exported;
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
static int lua_world_wait_rng_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_wait_rng_started) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&world_wait_lock);
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "schema", world_wait_rng_schema);
    status_uint(&row, "selected", world_wait_selected_count);
    status_uint(&row, "rows", world_wait_rng_exported);
    status_uint(&row, "applied", world_wait_rng_applied);
    status_uint(&row, "refused", world_wait_rng_refused);
    status_u64(&row, "open", world_wait_rng_open);
    status_u64(&row, "restore_open", world_wait_rng_restore_open);
    status_flag(&row, "closed", world_wait_restoring);
    status_text(&row, "global_sync", "0");
    status_text(&row, "exception_cleanup", "0");
    if (world_wait_rng_schema == 2) {
        status_uint(&row, "observed", world_wait_rng_observed);
    }
    ReleaseSRWLockShared(&world_wait_lock);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
