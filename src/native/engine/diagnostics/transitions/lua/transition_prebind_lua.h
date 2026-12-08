/* Transition prebind receipt, Lua surface: arming, the status row and the receipt rows.
 * gate.player_transition_prebind_config(run), gate.player_transition_prebind_status(),
 * gate.player_transition_prebind_row(n). Used by tools/dev/native_gate_transition.lua.
 * Turn on: native_gate_player_transition_prebind_receipt = true (diagnostic, off by default).
 * Module: diagnostics/transitions/transition_prebind.h. History: docs/native/history/transition_prebind.md */

/* Entry points (Lua methods registered in core/gate.c; caller tools/dev/native_gate_transition.lua).
 *   player_transition_prebind_config(run)  at the load, before the first step: arm the receipt for this run
 *   player_transition_prebind_status()     at each drain and at the stop: the ledger's counters
 *   player_transition_prebind_row(n)       at each drain: receipt row n (1..3), once each, in order */

/* ---- Arming ---- */

/* gate.player_transition_prebind_config(run): 1 when armed for the run's 64-hex token. */
static int lua_player_transition_prebind_config(lua_State *L) {
    size_t length = 0;
    const char *run = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, length == 64 && run && !memchr(run, 0, length) && transition_prebind_config(run));
    return 1;
}

/* ---- Status ---- */

/* gate.player_transition_prebind_status(): the row PLAYER_TRANSITION_PREBIND_STOP; nil off the UI thread or
 * when off. Its fixed zeros say on every run that the receipt is no lease; tools require them. */
static int lua_player_transition_prebind_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !transition_prebind_enabled) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[768];
    AcquireSRWLockShared(&transition_lock);
    transition_prebind_ledger *p = &transition_prebind;
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "1");
    status_text(&row, "capacity", "3");
    status_uint(&row, "count", p->count);
    status_uint(&row, "rows", p->exported);
    status_uint(&row, "source", p->reserved);
    status_uint(&row, "returns", p->returned);
    status_uint(&row, "pending", p->pending);
    status_uint(&row, "finalized", p->finalized);
    status_uint(&row, "poison", p->poison);
    status_u64(&row, "open", transition_open);
    status_u64(&row, "restore_open", transition_restore_open);
    status_uint(&row, "closing", transition_closing);
    status_text(&row, "run", p->run);
    status_hex_u64(&row, "image", (unsigned long long)(uintptr_t)image);
    status_text(&row, "atomic_lease", "0");
    status_text(&row, "allocation_generation_known", "0");
    status_text(&row, "queue_exception_cleanup", "0");
    status_u64(&row, "action_tick", p->action_tick);
    status_u64(&row, "action_clock", p->action_clock);
    status_uint(&row, "action_thread", p->action_thread);
    status_u64(&row, "action_ticket", p->action_ticket);
    status_u64(&row, "action_dispatch", p->action_dispatch);
    ReleaseSRWLockShared(&transition_lock);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}

/* ---- Receipt rows ---- */

/* The prebind row's fields before the transition state. */
static void transition_prebind_fields(status_row *line, unsigned index, const transition_prebind_row *row,
                                      const char *bytes) {
    status_word(line, "PLAYER_TRANSITION_PREBIND");
    status_text(line, "schema", "1");
    status_uint(line, "ordinal", index);
    status_uint(line, "phase", row->phase);
    status_uint(line, "thread", row->thread);
    status_uint(line, "boot", row->boot);
    status_u64(line, "tick", row->tick);
    status_u64(line, "clock", row->clock);
    status_u64(line, "event", row->event);
    status_u64(line, "ticket", row->ticket);
    status_u64(line, "parent", row->parent);
    status_hex(line, "caller", row->caller);
    status_hex_u64(line, "command", row->command);
    status_text(line, "bytes", bytes);
    status_hex_u64(line, "registry", row->registry.registry);
    status_hex_u64(line, "page", row->registry.page);
    status_hex_u64(line, "block", row->registry.block);
    status_uint(line, "index", row->registry.index);
    status_uint(line, "lane", row->registry.lane);
    status_uint(line, "generation", row->registry.generation);
    status_uint(line, "status", row->registry.status);
}
/* gate.player_transition_prebind_row(n): row n (PLAYER_TRANSITION_PREBIND) once, in order; nil otherwise. */
static int lua_player_transition_prebind_row(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    transition_prebind_row row;
    unsigned index = 0;
    if (GetCurrentThreadId() != ui_thread || !transition_prebind_enabled || !isfinite(number) ||
        floor(number) != number || number < 1 || number > 3) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockExclusive(&transition_lock);
    if (number == transition_prebind.exported + 1 && number <= transition_prebind.count) {
        index = (unsigned)number;
        row = transition_prebind.rows[index - 1];
    }
    ReleaseSRWLockExclusive(&transition_lock);
    if (!index) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1536], bytes[33];
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 16; i++) {
        bytes[i * 2] = hex[row.bytes[i] >> 4];
        bytes[i * 2 + 1] = hex[row.bytes[i] & 15];
    }
    bytes[32] = 0;
    status_row line = status_begin(out, sizeof(out));
    transition_prebind_fields(&line, index, &row, bytes);
    if (status_fits(&line)) {
        const int added = transition_state_format(&row.state, 0, status_at(&line), status_room(&line));
        status_counted(&line, added);
    }
    if (!status_fits(&line)) {
        p_lua_pushnil(L);
    } else {
        AcquireSRWLockExclusive(&transition_lock);
        ++transition_prebind.exported;
        ReleaseSRWLockExclusive(&transition_lock);
        p_lua_pushlstring(L, out, (size_t)status_length(&line));
    }
    return 1;
}
