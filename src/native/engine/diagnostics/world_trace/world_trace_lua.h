/* World trace, Lua surface: arming (early list or tick 1), the rows and the status row.
 * gate.world_trace_config(list, last), gate.world_trace(last), gate.world_trace_row(n),
 * gate.world_trace_status(). Used by tools/dev/native_gate_probe.lua. The module is world_trace.h.
 * Turn on: native_gate_world_trace_ticks = 2..12 (diagnostic, off); watches: native_gate_world_hash_watch.
 * History: docs/native/history/world_trace.md */

/* Entry points (Lua methods registered in core/gate.c; called by the probe on the UI thread).
 *   world_trace_config(list, last)   at the load, with native_gate_world_trace_early: the early watch list
 *   world_trace(last)                at tick 1: arm from the world hash's watches, or check the early list
 *   world_trace_row(n)               each drain: n = 0 gives the count, n = 1.. one row each, in order
 *   world_trace_status()             at the stop: the WORLD_TRACE_STOP row */

/* ---- Arming ---- */

/* One record becomes 27 rows: the call, then a state row and 12 data rows before and after. */
#define WORLD_TRACE_ROWS 27u
static int lua_world_trace_config(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    double last = p_lua_tonumber(L, 2);
    /* No accept_ui: a loading-UI reload repeats this call, and the manifest checks the thread itself. */
    p_lua_pushnumber(L, isfinite(last) && floor(last) == last && last >= 2 && last <= 12 &&
                                world_trace_manifest(text, size, (unsigned)last));
    return 1;
}
/* 1 when armed and the baseline snapshots are clean. With the early list it only checks it and takes them. */
static int lua_world_trace(lua_State *L) {
    double last = p_lua_tonumber(L, 1);
    if (!accept_ui() || !stats.active || stats.issued != 1 || !isfinite(last) || floor(last) != last ||
        last < 2 || last > 12 || !world_hash_scans || world_hash_failures || !world_hash_watch_count ||
        (!world_trace_early && world_trace_events) || !ship_installed || !nav_installed || !agent_installed ||
        !flight_installed || !spline_installed || !world_trace_layout_pins()) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    if (world_trace_early) {
        if (world_trace_early_failures || world_trace_failures ||
            world_trace_bound != world_hash_watch_count || world_trace_last_tick != (unsigned)last) {
            p_lua_pushnumber(L, 0);
            return 1;
        }
        for (unsigned i = 0; i < world_hash_watch_count; i++) {
            world_hash_watch *a = &world_hash_watches[i];
            world_trace_watch *b = &world_trace_watches[i];
            if (a->saved != b->saved || a->runtime != b->runtime || a->object != b->object) {
                p_lua_pushnumber(L, 0);
                return 1;
            }
        }
        p_lua_pushnumber(L, world_trace_boundary(WT_BASELINE));
        return 1;
    }
    for (unsigned i = 0; i < world_hash_watch_count; i++) {
        world_hash_watch *source = &world_hash_watches[i];
        world_trace_watch *w = &world_trace_watches[i];
        unsigned char *slots;
        for (unsigned j = 0; j < ACTOR_CAPACITY; j++) {
            if (source->object == actor_components[j]) {
                p_lua_pushnumber(L, 0);
                return 1;
            }
        }
        *w = (world_trace_watch){
                .saved = source->saved, .runtime = source->runtime, .object = source->object};
        if (!w->object || !read_local(w->object + 0x200, &w->controller, 8) ||
            !read_local(w->controller + 0x30, &slots, 8) || !slots) {
            p_lua_pushnumber(L, 0);
            return 1;
        }
        w->agent = slots - 0xad0;
    }
    world_trace_watch_count = world_hash_watch_count;
    if (!world_trace_prepare((unsigned)last)) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    for (unsigned i = 0; i < world_trace_watch_count; i++) {
        world_trace_event *event =
                world_trace_begin(WT_BASELINE, world_trace_watches[i].object, NULL, 0, 0, 0, 0);
        world_trace_end(event);
    }
    p_lua_pushnumber(L, world_trace_failures == 0);
    return 1;
}

/* ---- Status ---- */

static int lua_world_trace_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || (!world_trace_events && !world_trace_early)) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned ready = world_trace_ready();
    LONG64 count = InterlockedCompareExchange64(&world_trace_count, 0, 0);
    unsigned imports = 0;
    for (unsigned i = 0; i < world_trace_watch_count; i++) {
        imports += world_trace_imports[i];
    }
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "3");
    status_uint(&row, "watches", world_trace_watch_count);
    status_uint(&row, "first", world_trace_early ? 0 : 2);
    status_uint(&row, "last", world_trace_last_tick);
    status_uint(&row, "capacity", WORLD_TRACE_MAX);
    status_u64(&row, "reserved", count);
    status_uint(&row, "complete", ready);
    status_uint(&row, "rows", world_trace_exported);
    status_u64(&row, "failures", InterlockedCompareExchange64(&world_trace_failures, 0, 0));
    status_u64(&row, "dropped", InterlockedCompareExchange64(&world_trace_dropped, 0, 0));
    status_u64(&row, "unmatched", (count > WORLD_TRACE_MAX ? WORLD_TRACE_MAX : count) - ready);
    status_uint(&row, "early", world_trace_early);
    status_uint(&row, "early_bound", world_trace_bound);
    status_uint(&row, "early_imports", imports);
    status_u64(&row, "early_failures", world_trace_early_failures);
    status_text(&row, "early_stage", world_trace_early_stage);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}

/* ---- Rows ---- */

/* lua_world_trace_row's event row: the hooked call. */
static void world_trace_event_fields(status_row *row, unsigned index, const world_trace_event *e,
                                     const world_trace_watch *w, const char *hook) {
    status_word(row, "WORLD_TRACE_EVENT");
    status_uint(row, "event", index + 1);
    status_u64(row, "tick", e->tick);
    status_hex64(row, "id", w->saved);
    status_text(row, "hook", hook);
    status_u64(row, "parent", e->parent);
    status_u64(row, "enter", e->enter);
    status_u64(row, "leave", e->leave);
    status_uint(row, "thread", e->thread);
    status_uint(row, "ui", e->ui);
    status_uint(row, "errors", e->errors);
    status_hex_digits(row, "dt", e->dt, 8);
    status_hex64(row, "time", e->time);
    status_uint(row, "cheap", e->cheap);
    status_uint(row, "player", e->player);
    status_uint(row, "boot", e->boot);
    status_hex(row, "caller", e->caller);
    status_text(row, "script", e->script[0] ? e->script : "-");
    status_hex_u64(row, "pc_before", e->pc_before);
    status_hex_u64(row, "pc_after", e->pc_after);
}
/* lua_world_trace_row's state row: one snapshot's scalars. */
static void world_trace_state_fields(status_row *row, unsigned index, const char *phase,
                                     const world_trace_snapshot *s) {
    status_word(row, "WORLD_TRACE_STATE");
    status_uint(row, "event", index + 1);
    status_text(row, "phase", phase);
    status_hex64(row, "rng", s->rng);
    status_hex64(row, "tls_time", s->tls_time);
    status_uint(row, "view", s->tls_view);
    status_uint(row, "read", s->read);
    status_uint(row, "write", s->write);
    status_uint(row, "read_end", s->read_end);
    status_uint(row, "write_end", s->write_end);
    status_hex(row, "model", s->model_rva);
    status_uint(row, "model_bytes", s->model_length);
    status_uint(row, "stage", s->stage);
    status_uint(row, "main_count", s->queue_count[0]);
    status_uint(row, "main_capacity", s->queue_capacity[0]);
    status_uint(row, "pending_count", s->queue_count[1]);
    status_uint(row, "pending_capacity", s->queue_capacity[1]);
    status_uint(row, "unknown_refs", s->queue_unknown_refs);
}
/* lua_world_trace_row's data row: one block of a snapshot as hexadecimal ('-' when empty); 0 when it does not
 * fit whole. */
static int world_trace_data(status_row *row, unsigned index, const char *phase, unsigned block,
                            const world_trace_event *e, const world_trace_snapshot *s) {
    const char *names[] = {"banks", "params",  "agent",      "model",         "slot",      "nav",
                           "timer", "manager", "main_queue", "pending_queue", "main_refs", "pending_refs"};
    const unsigned char *data[] = {s->banks,    s->params,   s->agent_state,   s->model,
                                   s->slot,     s->nav,      s->agent_timer,   s->manager,
                                   s->queue[0], s->queue[1], s->queue_refs[0], s->queue_refs[1]};
    const unsigned lengths[] = {sizeof(s->banks),
                                sizeof(s->params),
                                sizeof(s->agent_state),
                                s->model_length,
                                e->slot ? sizeof(s->slot) : 0,
                                sizeof(s->nav),
                                sizeof(s->agent_timer),
                                sizeof(s->manager),
                                s->queue_count[0] * WORLD_TRACE_COMMAND_BYTES,
                                s->queue_count[1] * WORLD_TRACE_COMMAND_BYTES,
                                s->queue_count[0] * 12,
                                s->queue_count[1] * 12};
    status_word(row, "WORLD_TRACE_DATA");
    status_uint(row, "event", index + 1);
    status_text(row, "phase", phase);
    status_text(row, "block", names[block - 1]);
    status_key(row, "bytes");
    static const char digits[] = "0123456789abcdef";
    unsigned length = lengths[block - 1];
    if (!status_has_room(row, length * 2)) {
        return 0;
    }
    char *at = status_at(row);
    for (unsigned i = 0; i < length; i++) {
        unsigned char value = data[block - 1][i];
        at[2 * i] = digits[value >> 4];
        at[2 * i + 1] = digits[value & 15];
    }
    status_counted(row, (int)(length * 2));
    if (!length) {
        status_append_text(row, "-");
    }
    return 1;
}
/* WORLD_TRACE_EVENT, then WORLD_TRACE_STATE and the WORLD_TRACE_DATA blocks (hex) before and after. */
static int lua_world_trace_row(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || (!world_trace_events && !world_trace_early) ||
        !isfinite(number) || floor(number) != number || number < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned count = world_trace_ready() * WORLD_TRACE_ROWS;
    if (number == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (number > count || number != world_trace_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned index = ((unsigned)number - 1) / WORLD_TRACE_ROWS,
             row = ((unsigned)number - 1) % WORLD_TRACE_ROWS;
    world_trace_event *e = &world_trace_events[index];
    world_trace_watch *w = &world_trace_watches[e->watch];
    const char *kinds[] = {"baseline", "ship",        "nav",        "agent", "steering", "spline",
                           "loaded",   "path_before", "path_after", "ai",    "pending",  "order"};
    char out[8192];
    status_row line = status_begin(out, sizeof(out));
    if (!row) {
        world_trace_event_fields(&line, index, e, w, kinds[e->kind]);
    } else {
        unsigned phase = (row - 1) / 13, block = (row - 1) % 13;
        world_trace_snapshot *s = phase ? &e->after : &e->before;
        const char *name = phase ? "after" : "before";
        if (!block) {
            world_trace_state_fields(&line, index, name, s);
        } else if (!world_trace_data(&line, index, name, block, e, s)) {
            p_lua_pushnil(L);
            return 1;
        }
    }
    if (!status_fits(&line)) {
        p_lua_pushnil(L);
        return 1;
    }
    ++world_trace_exported;
    p_lua_pushlstring(L, out, (size_t)status_length(&line));
    return 1;
}
