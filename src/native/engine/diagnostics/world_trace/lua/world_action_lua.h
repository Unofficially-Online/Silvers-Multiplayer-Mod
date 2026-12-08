/* World action trace, Lua surface: arming, the event rows and the status row.
 * gate.world_action_trace_config(manifest), gate.world_action_trace_row(n), gate.world_action_trace_status().
 * Used by tools/dev/native_gate_probe.lua. The module is diagnostics/world_trace/world_action.h.
 * Turn on: native_gate_world_action_manifest (diagnostic, off by default).
 * History: docs/native/history/world_action.md */

/* Entry points (Lua methods registered in core/gate.c; called by the probe on the UI thread).
 *   world_action_trace_config(manifest)   at the load: start the trace (world_action_configure)
 *   world_action_trace_row(n)             each drain: n = 0 gives the count, n = 1.. one row each, in order
 *   world_action_trace_status()           at the stop: the WORLD_ACTION_STOP row
 *   world_action_status(out, size)        the status text; also the test */

/* ---- Row limits ---- */

/* Three rows per action: the action, then its guard read before and after. */
#define WORLD_ACTION_ROWS 3u
#define WORLD_ACTION_ROW_CAP 2048u

/* ---- Arming ---- */

static int lua_world_action_trace_config(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, world_action_configure(text, length));
    return 1;
}

/* ---- Status ---- */

/* The counters; -1 when they do not fit. */
static int world_action_status(char *out, size_t capacity) {
    AcquireSRWLockShared(&world_action_lock);
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "1");
    status_uint(&row, "capacity", WORLD_ACTION_MAX);
    status_uint(&row, "selected", world_action_selected_count);
    status_u64(&row, "reserved", world_action_reserved);
    status_uint(&row, "complete", world_action_ready());
    status_uint(&row, "rows", world_action_exported);
    status_u64(&row, "failures", world_action_failures);
    status_u64(&row, "dropped", world_action_dropped);
    status_u64(&row, "calls", world_action_calls);
    status_u64(&row, "other_owner", world_action_other_owner);
    status_u64(&row, "other_script", world_action_other_script);
    status_u64(&row, "other_context", world_action_other_context);
    status_u64(&row, "other_phase", world_action_other_phase);
    status_u64(&row, "unknown", world_action_unknown);
    status_u64(&row, "threads", world_action_threads);
    status_u64(&row, "open", world_action_open);
    status_u64(&row, "peak", world_action_peak);
    status_u64(&row, "restore_open", world_action_restore_open);
    status_flag(&row, "closed", world_action_closing);
    status_u64(&row, "unknown_rng", world_action_unknown_rng);
    status_text(&row, "value_coverage", "0");
    status_text(&row, "chance_coverage", "0");
    status_text(&row, "exception_cleanup", "0");
    ReleaseSRWLockShared(&world_action_lock);
    return status_end_or_negative(&row);
}
static int lua_world_action_trace_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_action_started) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1024];
    int n = world_action_status(out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}

/* ---- Event rows ---- */

/* world_action_format's part 0: the action call and the guard before it. */
static void world_action_call(status_row *row, const world_action_event *e, unsigned event) {
    const world_action_guard *g = &e->before;
    status_word(row, "WORLD_ACTION_EVENT");
    status_uint(row, "event", event);
    status_text(row, "part", "0");
    status_uint(row, "selected", e->selected);
    status_uint(row, "errors", e->errors);
    status_uint(row, "stage", e->stage);
    status_uint(row, "thread", e->thread);
    status_uint(row, "ui", e->ui);
    status_uint(row, "boot", e->boot);
    status_u64(row, "tick", e->tick);
    status_u64(row, "enter", e->enter);
    status_u64(row, "leave", e->leave);
    status_u64(row, "parent", e->parent);
    status_uint(row, "depth", e->depth);
    status_uint(row, "children", e->children);
    status_uint(row, "unobserved_children", e->unobserved_children);
    status_hex64(row, "id", g->saved);
    status_text(row, "name", g->name[0] ? g->name : "-");
    status_uint(row, "version", g->version);
    status_u64(row, "slot", g->index);
    status_hex64(row, "program_hash", g->program_hash);
    status_hex_u64(row, "type", g->vtable >= (uintptr_t)image ? X4R(g->vtable) : 0);
    status_hex_u64(row, "action", g->action >= (uintptr_t)image ? X4R(g->action) : 0);
    status_hex(row, "chance", g->chance);
    status_hex64(row, "rng_before", e->rng_before);
    status_hex64(row, "rng_after", e->rng_after);
    status_u64(row, "pc_before", e->pc_before);
    status_u64(row, "pc_after", e->pc_after);
    status_hex(row, "flags_before", e->flags_before);
    status_hex(row, "flags_after", e->flags_after);
}
/* world_action_format's parts 1 and 2: the guard and the queue phase before and after the call. */
static void world_action_guard_part(status_row *row, unsigned event, unsigned part,
                                    const world_action_guard *g, const world_queue_phase_sample *p) {
    status_word(row, "WORLD_ACTION_EVENT");
    status_uint(row, "event", event);
    status_uint(row, "part", part);
    status_hex_u64(row, "node", g->node);
    status_hex_u64(row, "exec", g->exec);
    status_hex_u64(row, "frame", g->frame);
    status_hex_u64(row, "current", g->current);
    status_hex_u64(row, "context", g->context);
    status_hex_u64(row, "lifetime", g->lifetime);
    status_hex_u64(row, "entity", g->entity);
    status_hex_u64(row, "runtime", g->runtime);
    status_hex_u64(row, "script", g->script);
    status_hex_u64(row, "program", g->program);
    status_hex_u64(row, "begin", g->begin);
    status_hex_u64(row, "end", g->end);
    status_hex_u64(row, "vtable", g->vtable);
    status_hex_u64(row, "target", g->action);
    status_hex64(row, "id", g->saved);
    status_text(row, "name", g->name[0] ? g->name : "-");
    status_uint(row, "version", g->version);
    status_u64(row, "slot", g->index);
    status_hex64(row, "program_hash", g->program_hash);
    status_hex(row, "tag", g->tag);
    status_hex(row, "chance", g->chance);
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
/* Row part 0 (the action), 1 (guard before) or 2 (guard after); -1 when it does not fit. */
static int world_action_format(const world_action_event *e, unsigned event, unsigned part, char *out,
                               size_t capacity) {
    status_row row = status_begin(out, capacity);
    if (part == 0) {
        world_action_call(&row, e, event);
    } else if (part == 1 || part == 2) {
        world_action_guard_part(&row, event, part, part == 2 ? &e->after : &e->before,
                                part == 1 ? &e->phase_before : &e->phase_after);
    } else {
        return -1;
    }
    return status_end_or_negative(&row);
}
static int lua_world_action_trace_row(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    unsigned ready = world_action_ready() * WORLD_ACTION_ROWS;
    if (GetCurrentThreadId() != ui_thread || !world_action_started || !isfinite(value) || value < 0 ||
        floor(value) != value) {
        p_lua_pushnil(L);
        return 1;
    }
    if (value == 0) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (value > ready || value != world_action_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned row = (unsigned)value - 1;
    char out[WORLD_ACTION_ROW_CAP];
    int n = world_action_format(&world_action_events[row / WORLD_ACTION_ROWS], row / WORLD_ACTION_ROWS + 1,
                                row % WORLD_ACTION_ROWS, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    ++world_action_exported;
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
