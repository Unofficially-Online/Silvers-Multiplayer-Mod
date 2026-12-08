/* World values trace, Lua surface: arming, the value rows, the unknown owner rows and the status rows.
 * gate.world_values_config(), _cursors(), _row(n), _status(), _unknown_row(n), _unknown_identity_row(n),
 * _unknown_identity_status(). Used by tools/dev/native_gate_probe.lua. The module is world_values.h.
 * Turn on: native_gate_world_values, with native_gate_world_action_manifest (diagnostic, off by default).
 * History: docs/native/history/world_values.md */

/* Entry points (Lua methods registered in core/gate.c; called by the probe on the UI thread).
 *   world_values_config()                    at the load: configure the trace (world_values_hooks.h)
 *   world_values_cursors()                   the first drain: the three export cursors, kept over a reload
 *   world_values_row(n)                      each drain: n = 0 the count, n = 1.. one row (WORLD_VALUES_*)
 *   world_values_status()                    at the stop (WORLD_VALUES_STOP)
 *   world_values_unknown_row(n)              each drain: an unresolved action owner (WORLD_VALUES_UNKNOWN)
 *   world_values_unknown_identity_row(n)     each drain: its copied ancestry (WORLD_UNKNOWN_IDENTITY)
 *   world_values_unknown_identity_status()   at the stop
 *   world_values_status(out, size), world_values_format(...)   also the tests */

/* ---- Value rows ---- */

#define WORLD_VALUES_ROW_CAP 2048u
static void world_values_hex(const void *data, size_t size, char *out) {
    const unsigned char *bytes = data;
    const char *digits = "0123456789abcdef";
    for (size_t i = 0; i < size; i++) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[size * 2] = 0;
}
/* Event, value and phase rows, and for a find one row per candidate before and after. */
static unsigned world_values_event_rows(const world_values_event *e) {
    return 3 + (e->kind == 1 ? (unsigned)e->before.count + (unsigned)e->after.count : 0);
}
static unsigned world_values_rows(void) {
    unsigned rows = 0, ready = world_values_ready();
    for (unsigned i = 0; i < ready; i++) {
        rows += world_values_event_rows(&world_values_events[i]);
    }
    return rows;
}
/* The WORLD_VALUES_STOP text; -1 when it does not fit. */
static int world_values_status(char *out, size_t size) {
    AcquireSRWLockShared(&world_values_lock);
    status_row row = status_begin(out, size);
    status_text(&row, "schema", "1");
    status_uint(&row, "capacity", WORLD_VALUES_MAX);
    status_uint(&row, "candidate_capacity", WORLD_VALUES_CANDIDATES);
    status_u64(&row, "reserved", world_values_reserved);
    status_uint(&row, "complete", world_values_ready());
    status_uint(&row, "rows", world_values_exported);
    status_u64(&row, "failures", world_values_failures);
    status_u64(&row, "dropped", world_values_dropped);
    status_u64(&row, "calls", world_values_calls);
    status_u64(&row, "other_scope", world_values_other_scope);
    status_u64(&row, "other_type", world_values_other_type);
    status_u64(&row, "open", world_values_open);
    status_u64(&row, "peak", world_values_peak);
    status_u64(&row, "restore_open", world_values_restore_open);
    status_uint(&row, "sites", world_values_sites);
    status_flag(&row, "closed", world_values_closing);
    status_u64(&row, "patch_failures", world_values_patch_failures);
    status_uint(&row, "patch_errors", world_values_patch_errors);
    status_uint(&row, "protection_pending", world_values_pending(0));
    status_uint(&row, "flush_pending", world_values_pending(1));
    status_u64(&row, "unknown_total", world_values_unknown_total);
    status_uint(&row, "unknown_samples", world_values_unknown_reserved);
    status_uint(&row, "unknown_rows", world_values_unknown_exported);
    status_u64(&row, "unknown_omitted", world_values_unknown_omitted);
    status_u64(&row, "reason1", world_values_unknown_counts[1]);
    status_u64(&row, "reason2", world_values_unknown_counts[2]);
    status_u64(&row, "reason3", world_values_unknown_counts[3]);
    status_u64(&row, "reason4", world_values_unknown_counts[4]);
    status_u64(&row, "reason5", world_values_unknown_counts[5]);
    status_u64(&row, "reason6", world_values_unknown_counts[6]);
    status_u64(&row, "reason7", world_values_unknown_counts[7]);
    status_text(&row, "exception_cleanup", "0");
    ReleaseSRWLockShared(&world_values_lock);
    return status_end_or_negative(&row);
}
/* world_values_format's part 0: the call. */
static void world_values_row_call(status_row *row, const world_values_event *e, unsigned event) {
    status_word(row, "WORLD_VALUES_EVENT");
    status_uint(row, "event", event);
    status_uint(row, "kind", e->kind);
    status_uint(row, "errors", e->errors);
    status_uint(row, "thread", e->thread);
    status_uint(row, "action", e->parent_action);
    status_uint(row, "candidate", e->parent_candidate);
    status_uint(row, "children", e->children);
    status_u64(row, "enter", e->enter);
    status_u64(row, "leave", e->leave);
    status_hex_u64(row, "caller", e->caller);
    status_hex_u64(row, "result", e->result);
    status_hex64(row, "rng_before", e->rng_before);
    status_hex64(row, "rng_after", e->rng_after);
    status_u64(row, "pc_before", e->pc_before);
    status_u64(row, "pc_after", e->pc_after);
    status_hex(row, "flags_before", e->flags_before);
    status_hex(row, "flags_after", e->flags_after);
    status_hex_u64(row, "a", e->arguments[0]);
    status_hex_u64(row, "b", e->arguments[1]);
    status_hex_u64(row, "c", e->arguments[2]);
    status_hex_u64(row, "d", e->arguments[3]);
}
/* world_values_format's part 1: the value, its declaration and the candidate arrays' bounds. */
static void world_values_row_value(status_row *row, const world_values_event *e, unsigned event) {
    char raw[33], payload[33], declaration[69], optional_before[65], optional_after[65];
    world_values_hex(e->value.raw, 16, raw);
    world_values_hex(e->value.payload, 16, payload);
    world_values_hex(e->declaration, sizeof(e->declaration), declaration);
    world_values_hex(&e->optional_before, sizeof(e->optional_before), optional_before);
    world_values_hex(&e->optional_after, sizeof(e->optional_after), optional_after);
    status_word(row, "WORLD_VALUES_VALUE");
    status_uint(row, "event", event);
    status_hex(row, "tag", e->value.tag);
    status_uint(row, "kind", e->value.kind);
    status_text(row, "raw", raw);
    status_text(row, "payload", payload);
    status_hex_u64(row, "runtime", e->value.runtime);
    status_hex64(row, "saved", e->value.saved);
    status_text(row, "declaration", declaration);
    status_text(row, "optional_before", optional_before);
    status_text(row, "optional_after", optional_after);
    status_hex_u64(row, "begin_before", e->before.begin);
    status_hex_u64(row, "end_before", e->before.end);
    status_hex_u64(row, "capacity_before", e->before.capacity);
    status_u64(row, "count_before", e->before.count);
    status_hex_u64(row, "begin_after", e->after.begin);
    status_hex_u64(row, "end_after", e->after.end);
    status_hex_u64(row, "capacity_after", e->after.capacity);
    status_u64(row, "count_after", e->after.count);
}
/* One queue phase sample's fields, each key with its suffix (status_before=, ...). */
static void world_values_row_phase(status_row *row, const world_queue_phase_sample *p, const char *suffix) {
    status_key_join(row, "status", suffix);
    status_append_uint(row, p->status);
    status_key_join(row, "eligible", suffix);
    status_append_uint(row, p->eligible);
    status_key_join(row, "app", suffix);
    status_append_hex(row, p->app_flags);
    status_key_join(row, "vbi", suffix);
    status_append_uint(row, p->vbi_loading);
    status_key_join(row, "view", suffix);
    status_append_uint(row, p->view);
    status_key_join(row, "main", suffix);
    status_append_uint(row, p->main);
    status_key_join(row, "elapsed", suffix);
    status_append_u64(row, p->elapsed);
    status_key_join(row, "tls", suffix);
    status_append_hex64(row, p->tls_time);
    status_key_join(row, "game", suffix);
    status_append_hex64(row, p->game);
    status_key_join(row, "real", suffix);
    status_append_hex64(row, p->real);
    status_key_join(row, "saved", suffix);
    status_append_hex64(row, p->saved);
}
/* world_values_format's part 3 on of a kind-1 call: one candidate of the arrays before, then after; 0 when
 * there is no such candidate. */
static int world_values_row_candidate(status_row *row, const world_values_event *e, unsigned event,
                                      unsigned part) {
    unsigned index = part - 3, phase = index >= e->before.count;
    if (phase) {
        index -= (unsigned)e->before.count;
    }
    const world_values_candidates *v = phase ? &e->after : &e->before;
    if (index >= v->count || index >= WORLD_VALUES_CANDIDATES) {
        return 0;
    }
    const world_values_component *item = &v->items[index];
    status_word(row, "WORLD_VALUES_ARRAY");
    status_uint(row, "event", event);
    status_uint(row, "phase", phase);
    status_uint(row, "index", index);
    status_hex_u64(row, "object", item->object);
    status_hex_u64(row, "runtime", item->runtime);
    status_hex64(row, "saved", item->saved);
    status_hex(row, "type", item->type);
    status_uint(row, "valid", item->valid);
    return 1;
}
/* Part 0 the call, 1 the value, 2 the phase, 3.. the candidates; -1 when it does not fit. */
static int world_values_format(const world_values_event *e, unsigned event, unsigned part, char *out,
                               size_t size) {
    status_row row = status_begin(out, size);
    if (part == 0) {
        world_values_row_call(&row, e, event);
    } else if (part == 1) {
        world_values_row_value(&row, e, event);
    } else if (part == 2) {
        status_word(&row, "WORLD_VALUES_PHASE");
        status_uint(&row, "event", event);
        world_values_row_phase(&row, &e->phase_before, "_before");
        world_values_row_phase(&row, &e->phase_after, "_after");
    } else if (e->kind != 1 || !world_values_row_candidate(&row, e, event, part)) {
        return -1;
    }
    return status_end_or_negative(&row);
}

/* ---- Arming and cursors ---- */

static int lua_world_values_config(lua_State *L) {
    p_lua_pushnumber(L, world_values_configure());
    return 1;
}
static int lua_world_values_cursors(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_values_started) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushnumber(L, world_values_exported);
    p_lua_pushnumber(L, world_values_unknown_exported);
    p_lua_pushnumber(L, world_unknown_identity_exported);
    return 3;
}

/* ---- Unknown owner rows (diagnostics/world_trace/world_unknown.h) ---- */

/* Two rows (script, owner) and one per ancestor hop. */
static unsigned world_unknown_identity_parts(const wui_result *r) {
    unsigned count =
            r->before.script.d[5] > r->after.script.d[5] ? r->before.script.d[5] : r->after.script.d[5];
    return 2 + (count > WUI_HOPS ? WUI_HOPS : count);
}
static unsigned world_unknown_identity_rows(void) {
    unsigned rows = 0, ready = world_values_unknown_ready();
    for (unsigned i = 0; i < ready; i++) {
        rows += world_unknown_identity_parts(&world_values_unknown_events[i].identity);
    }
    return rows;
}
static int world_unknown_identity_format(const wui_result *r, unsigned sample, unsigned part, char *out,
                                         size_t size) {
    unsigned char bytes[WUI_OBJECT_BYTES];
    char before[WUI_OBJECT_BYTES * 2 + 1], after[WUI_OBJECT_BYTES * 2 + 1];
    if (part >= world_unknown_identity_parts(r)) {
        return -1;
    }
    unsigned n = wui_encode(r, 0, part, bytes);
    world_values_hex(bytes, n, before);
    n = wui_encode(r, 1, part, bytes);
    world_values_hex(bytes, n, after);
    status_row row = status_begin(out, size);
    status_word(&row, "WORLD_UNKNOWN_IDENTITY");
    status_text(&row, "schema", "1");
    status_uint(&row, "sample", sample);
    status_uint(&row, "part", part);
    status_uint(&row, "reads", r->reads);
    status_uint(&row, "bytes", r->bytes);
    status_uint(&row, "error", r->error);
    status_uint(&row, "stopped", r->stopped);
    status_uint(&row, "boundary", r->boundary);
    status_text(&row, "before", before);
    status_text(&row, "after", after);
    return status_end_or_negative(&row);
}
static int lua_world_values_unknown_identity_row(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    unsigned rows = world_unknown_identity_rows();
    if (GetCurrentThreadId() != ui_thread || !world_values_started || !isfinite(value) || value < 0 ||
        floor(value) != value) {
        p_lua_pushnil(L);
        return 1;
    }
    if (!value) {
        p_lua_pushnumber(L, rows);
        return 1;
    }
    if (value > rows || value != world_unknown_identity_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned part = (unsigned)value - 1, ready = world_values_unknown_ready();
    for (unsigned i = 0; i < ready; i++) {
        unsigned count = world_unknown_identity_parts(&world_values_unknown_events[i].identity);
        if (part >= count) {
            part -= count;
            continue;
        }
        char out[WORLD_VALUES_ROW_CAP];
        int n = world_unknown_identity_format(&world_values_unknown_events[i].identity, i + 1, part, out,
                                              sizeof(out));
        if (n < 0) {
            p_lua_pushnil(L);
        } else {
            ++world_unknown_identity_exported;
            p_lua_pushlstring(L, out, (size_t)n);
        }
        return 1;
    }
    p_lua_pushnil(L);
    return 1;
}
static int lua_world_values_unknown_identity_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_values_started) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[256];
    unsigned samples, complete, rows, exported, closed;
    uint64_t open;
    AcquireSRWLockShared(&world_values_lock);
    samples = world_values_unknown_reserved;
    complete = world_values_unknown_ready();
    rows = world_unknown_identity_rows();
    exported = world_unknown_identity_exported;
    open = (uint64_t)world_values_open;
    closed = world_values_closing != 0;
    ReleaseSRWLockShared(&world_values_lock);
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "1");
    status_uint(&row, "samples", samples);
    status_uint(&row, "complete", complete);
    status_uint(&row, "rows", rows);
    status_uint(&row, "exported", exported);
    status_u64(&row, "open", open);
    status_uint(&row, "closed", closed);
    status_uint(&row, "read_limit", WUI_READS);
    status_uint(&row, "byte_limit", WUI_BYTES);
    status_uint(&row, "hop_limit", WUI_HOPS);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
static int world_values_unknown_format(const world_values_unknown_event *e, unsigned index, char *out,
                                       size_t size) {
    const world_action_guard *g = &e->owner;
    const world_queue_phase_sample *p = &e->phase;
    status_row row = status_begin(out, size);
    status_word(&row, "WORLD_VALUES_UNKNOWN");
    status_uint(&row, "index", index);
    status_uint(&row, "reason", e->reason);
    status_uint(&row, "reads", e->reads);
    status_uint(&row, "owned", e->owned);
    status_uint(&row, "errors", e->errors);
    status_uint(&row, "thread", e->thread);
    status_uint(&row, "ui", e->ui);
    status_uint(&row, "boot", e->boot);
    status_u64(&row, "tick", e->tick);
    status_hex_u64(&row, "exec", e->exec);
    status_hex_u64(&row, "current", e->current);
    status_hex(&row, "raw_tag", e->raw_tag);
    status_hex_u64(&row, "raw_value", e->raw_value);
    status_hex(&row, "tag", g->tag);
    status_hex_u64(&row, "context", g->context);
    status_hex_u64(&row, "lifetime", g->lifetime);
    status_hex_u64(&row, "entity", g->entity);
    status_hex_u64(&row, "runtime", g->runtime);
    status_hex64(&row, "saved", g->saved);
    status_uint(&row, "phase_status", p->status);
    status_uint(&row, "eligible", p->eligible);
    status_hex(&row, "app", p->app_flags);
    status_uint(&row, "vbi", p->vbi_loading);
    status_uint(&row, "view", p->view);
    status_uint(&row, "main", p->main);
    status_u64(&row, "elapsed", p->elapsed);
    status_hex64(&row, "tls", p->tls_time);
    status_hex64(&row, "game", p->game);
    status_hex64(&row, "real", p->real);
    status_hex64(&row, "saved_time", p->saved);
    return status_end_or_negative(&row);
}
static int lua_world_values_unknown_row(lua_State *L) {
    double row = p_lua_tonumber(L, 1);
    unsigned ready = world_values_unknown_ready();
    if (GetCurrentThreadId() != ui_thread || !world_values_started || !isfinite(row) || row < 0 ||
        floor(row) != row) {
        p_lua_pushnil(L);
        return 1;
    }
    if (!row) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (row > ready || row != world_values_unknown_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[2048];
    int n = world_values_unknown_format(&world_values_unknown_events[(unsigned)row - 1], (unsigned)row, out,
                                        sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        ++world_values_unknown_exported;
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}

/* ---- Value rows and status for Lua ---- */

static int lua_world_values_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_values_started) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1024];
    int n = world_values_status(out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}
static int lua_world_values_row(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    unsigned rows = world_values_rows();
    if (GetCurrentThreadId() != ui_thread || !world_values_started || !isfinite(value) || value < 0 ||
        floor(value) != value) {
        p_lua_pushnil(L);
        return 1;
    }
    if (!value) {
        p_lua_pushnumber(L, rows);
        return 1;
    }
    if (value > rows || value != world_values_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned part = (unsigned)value - 1, ready = world_values_ready();
    for (unsigned i = 0; i < ready; i++) {
        unsigned count = world_values_event_rows(&world_values_events[i]);
        if (part >= count) {
            part -= count;
            continue;
        }
        char out[WORLD_VALUES_ROW_CAP];
        int n = world_values_format(&world_values_events[i], i + 1, part, out, sizeof(out));
        if (n < 0) {
            p_lua_pushnil(L);
        } else {
            ++world_values_exported;
            p_lua_pushlstring(L, out, (size_t)n);
        }
        return 1;
    }
    p_lua_pushnil(L);
    return 1;
}
