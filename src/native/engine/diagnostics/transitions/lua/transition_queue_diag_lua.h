/* Transition queue evidence, Lua surface: arming, the status row and the copied rows.
 * gate.player_transition_queue_evidence_config(run), gate.player_transition_queue_evidence_status(),
 * gate.player_transition_queue_evidence_row(n). Used by tools/dev/native_gate_transition.lua.
 * Turn on: native_gate_player_transition_queue_evidence = true (diagnostic, off by default).
 * Module: diagnostics/transitions/transition_queue_diag.h.
 * History: docs/native/history/transition_queue_diag.md */

/* Entry points (Lua methods registered in core/gate.c; caller tools/dev/native_gate_transition.lua).
 *   player_transition_queue_evidence_config(run)   at the load, before the first step: arm for this run
 *   player_transition_queue_evidence_status()      at each drain and at the stop: the counters
 *   player_transition_queue_evidence_row(n)        at each drain: copied row n, once each, in order
 *   transition_diag_format(row, n, out, size)      the row text; also diagnostics/transitions/tests */

/* ---- The row text ---- */

/* Row r as PLAYER_TRANSITION_QUEUE_DIAG; -1 when out is too small. Tools parse its keys. */
static int transition_diag_format(const transition_diag_row *r, unsigned ordinal, char *out,
                                  size_t capacity) {
    static const char hex[] = "0123456789abcdef";
    char first[33], second[33];
    for (unsigned i = 0; i < 16; i++) {
        first[2 * i] = hex[r->first[i] >> 4];
        first[2 * i + 1] = hex[r->first[i] & 15];
        second[2 * i] = hex[r->second[i] >> 4];
        second[2 * i + 1] = hex[r->second[i] & 15];
    }
    first[32] = second[32] = 0;
    status_row row = status_begin(out, capacity);
    status_word(&row, "PLAYER_TRANSITION_QUEUE_DIAG");
    status_text(&row, "schema", "1");
    status_uint(&row, "ordinal", ordinal);
    status_uint(&row, "kind", r->kind);
    status_u64(&row, "tick", r->tick);
    status_uint(&row, "boot", r->boot);
    status_uint(&row, "thread", r->thread);
    status_uint(&row, "bound", r->bound);
    status_uint(&row, "selection", r->selection);
    status_uint(&row, "watch", r->watch);
    status_uint(&row, "imports", r->imports);
    status_uint(&row, "id_generation", r->id_generation);
    status_hex64(&row, "runtime", r->runtime);
    status_hex64(&row, "saved", r->saved);
    status_hex_u64(&row, "command", r->command);
    status_hex_u64(&row, "agent", r->agent);
    status_hex_u64(&row, "object", r->object);
    status_hex_u64(&row, "imported_object", r->imported_object);
    status_hex_u64(&row, "bound_agent", r->bound_agent);
    status_hex_u64(&row, "manager", r->manager);
    status_uint(&row, "recipient_reads", r->recipient_reads);
    status_uint(&row, "manager_reads", r->manager_reads);
    status_uint(&row, "manager_match", r->manager_match);
    status_hex_u64(&row, "caller", r->caller);
    status_uint(&row, "reads", r->reads);
    status_uint(&row, "decode", r->decode);
    status_hex_u64(&row, "type", r->type);
    status_text(&row, "first", first);
    status_text(&row, "second", second);
    status_u64(&row, "parent", r->parent);
    status_uint(&row, "parent_kind", r->parent_kind);
    status_u64(&row, "order", r->order);
    status_uint(&row, "candidates", r->candidates);
    status_u64(&row, "source", r->source);
    status_uint(&row, "byte_match", r->byte_match);
    return status_end_or_negative(&row);
}

/* ---- Arming ---- */

/* gate.player_transition_queue_evidence_config(run): 1 when armed for the run's 64-hex token. */
static int lua_player_transition_queue_evidence_config(lua_State *L) {
    size_t n = 0;
    const char *run = p_lua_tolstring(L, 1, &n);
    p_lua_pushnumber(L, n == 64 && run && strlen(run) == n && transition_diag_config(run));
    return 1;
}

/* ---- Status and rows ---- */

/* gate.player_transition_queue_evidence_status(): the row PLAYER_TRANSITION_QUEUE_DIAG_STOP; its fixed zeros
 * say on every run that a row is a copy, never a ticket. */
static int lua_player_transition_queue_evidence_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !transition_diag_enabled || !transition_started) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[768];
    AcquireSRWLockShared(&transition_lock);
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "1");
    status_uint(&row, "capacity", TRANSITION_DIAG_MAX);
    status_uint(&row, "count", transition_diag_count);
    status_uint(&row, "rows", transition_diag_exported);
    status_u64(&row, "calls", transition_diag_calls);
    status_u64(&row, "unknown", transition_diag_unknown);
    status_u64(&row, "unreadable", transition_diag_unreadable);
    status_u64(&row, "ambiguous", transition_diag_ambiguous);
    status_u64(&row, "dropped", transition_diag_dropped);
    status_u64(&row, "open", transition_open);
    status_u64(&row, "restore_open", transition_restore_open);
    status_uint(&row, "closing", transition_closing);
    status_text(&row, "run", transition_diag_run);
    status_hex_u64(&row, "image", (unsigned long long)(uintptr_t)image);
    status_text(&row, "allocation_generation_known", "0");
    status_text(&row, "ticket_authority", "0");
    status_text(&row, "atomic_lease", "0");
    ReleaseSRWLockShared(&transition_lock);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
/* gate.player_transition_queue_evidence_row(n): copied row n once, in order; nil otherwise. */
static int lua_player_transition_queue_evidence_row(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    transition_diag_row row;
    if (GetCurrentThreadId() != ui_thread || !transition_diag_enabled || !transition_started ||
        !isfinite(number) || floor(number) != number || number < 1 || number > TRANSITION_DIAG_MAX) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&transition_lock);
    int ok = number == transition_diag_exported + 1 && number <= transition_diag_count;
    if (ok) {
        row = transition_diag_rows[(unsigned)number - 1];
    }
    ReleaseSRWLockShared(&transition_lock);
    if (!ok) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1024];
    int n = transition_diag_format(&row, (unsigned)number, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        ++transition_diag_exported;
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}
