/* Transition observer, Lua surface: starts the observer and exports what it saw, row by row.
 * gate.player_transition_watch_config(list, last), gate.player_transition_config(),
 * gate.player_transition_status(), gate.player_transition_row(n), gate.player_transition_watch(n),
 * gate.player_transition_ticket(n). Used by tools/dev/native_gate_transition.lua in the get-up fixture.
 * Turn on: native_gate_player_transition_observer = true (diagnostic, off by default).
 * Module: diagnostics/transitions/transition.h. History: docs/native/history/transition.md */

/* Entry points (Lua methods registered in core/gate.c; caller tools/dev/native_gate_transition.lua).
 *   player_transition_watch_config(list, last)   at the load: the separate saved watch (schema 2)
 *   player_transition_config()                    at the load, after the optional parts: install the hooks
 *   player_transition_status()                    each drain and at the stop (PLAYER_TRANSITION_STOP)
 *   player_transition_row(n)                      each drain: n = 0 the ready count, n = 1.. one event row
 *   player_transition_watch(n)                    each drain: the watched ship's state at the bind
 *   player_transition_ticket(n)                   after the stop: one model ticket row each
 *   transition_state_format(...)                  the state block of these rows and of the prebind rows
 * It includes the Lua surfaces of the queue evidence and the prebind receipt. */

/* ---- Row text ---- */

#define TRANSITION_ROW_CAP 2048u /* bytes of one row's text */
#include "diagnostics/transitions/lua/transition_queue_diag_lua.h"
/* The events complete so far, counted from the first: rows are read only up to there. */
static unsigned transition_ready(void) {
    unsigned count = (unsigned)(transition_count > TRANSITION_MAX ? TRANSITION_MAX : transition_count),
             ready = 0;
    while (ready < count && InterlockedCompareExchange(&transition_events[ready].complete, 0, 0)) {
        ++ready;
    }
    return ready;
}
/* A state block " s<phase>=..." for a row; -1 when out is too small. */
static int transition_state_format(const transition_state *s, unsigned phase, char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key_indexed(&row, "s", phase);
    status_append_hex64(&row, s->saved);
    status_append_text(&row, ",");
    status_append_hex64(&row, s->runtime);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->object);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->controller);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->agent);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->slots);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->faction);
    status_append_text(&row, ",");
    status_append_hex_u64(&row, s->model);
    status_append_text(&row, ",");
    status_append_hex(&row, s->controller_type);
    status_append_text(&row, ",");
    status_append_hex(&row, s->model_type);
    status_append_text(&row, ",");
    status_append_uint(&row, s->owns_agent);
    status_append_text(&row, ",");
    status_append_uint(&row, s->player);
    status_append_text(&row, ",");
    status_append_text(&row, s->owner[0] ? s->owner : "-");
    return status_end_or_negative(&row);
}
#include "diagnostics/transitions/lua/transition_prebind_lua.h"
/* Event e as PLAYER_TRANSITION with its two state blocks; -1 when out is too small. */
static int transition_format(const transition_event *e, unsigned index, char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_word(&row, "PLAYER_TRANSITION");
    status_uint(&row, "event", index);
    status_uint(&row, "kind", e->kind);
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "enter", e->enter);
    status_u64(&row, "leave", e->leave);
    status_u64(&row, "parent", e->parent);
    status_uint(&row, "thread", e->thread);
    status_uint(&row, "boot", e->boot);
    status_hex(&row, "caller", e->caller);
    status_uint(&row, "errors", e->errors);
    status_uint(&row, "arg", e->arg);
    status_uint(&row, "extra", e->extra);
    status_u64(&row, "queue", e->queue);
    status_u64(&row, "enqueue", e->enqueue);
    status_uint(&row, "queue_errors", e->queue_errors);
    status_uint(&row, "queue_valid", e->queue_valid);
    status_u64(&row, "transfer", e->transfer);
    status_u64(&row, "publication", e->publication);
    status_hex_u64(&row, "old", e->old_controller);
    status_hex_u64(&row, "new", e->new_controller);
    status_hex_u64(&row, "result", e->result);
    status_uint(&row, "old_owns", e->old_owns_after);
    status_uint(&row, "active0", e->active_before);
    status_uint(&row, "active1", e->active_after);
    if (!status_fits(&row)) {
        return -1;
    }
    const transition_state *states[2] = {&e->before, &e->after};
    for (unsigned i = 0; i < 2; i++) {
        int add = transition_state_format(states[i], i, status_at(&row), status_room(&row));
        if (add < 0) {
            return -1;
        }
        status_counted(&row, add);
    }
    return status_length(&row);
}

/* ---- Configure ---- */

/* gate.player_transition_config(): 1 when the hooks are in. */
static int lua_player_transition_config(lua_State *L) {
    p_lua_pushnumber(L, transition_configure());
    return 1;
}
/* gate.player_transition_watch_config(list, last): 1 when the saved watch is set, last 1..120. */
static int lua_player_transition_watch_config(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    double last = p_lua_tonumber(L, 2);
    int ok = isfinite(last) && last >= 1 && last <= 120 && floor(last) == last &&
             transition_saved_config(text, length, (unsigned)last);
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status ---- */

/* lua_player_transition_status's fields schema= to dropped= */
static void lua_player_transition_status_schema(status_row *row) {
    status_uint(row, "schema", transition_saved_count ? 2 : 1);
    status_uint(row, "capacity", TRANSITION_MAX);
    status_u64(row, "count", transition_count);
    status_uint(row, "complete", transition_ready());
    status_uint(row, "rows", transition_rows);
    status_u64(row, "failures", transition_failures);
    status_u64(row, "excluded", transition_excluded);
    status_u64(row, "dropped", transition_dropped);
}
/* gate.player_transition_status(): the row PLAYER_TRANSITION_STOP; nil off the UI thread or too early. */
static int lua_player_transition_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !transition_started) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&transition_lock);
    LONG64 open = transition_open, peak = transition_peak, restore_open = transition_restore_open;
    unsigned sites = transition_sites, enabled = transition_enabled;
    ReleaseSRWLockShared(&transition_lock);
    char out[1536];
    status_row row = status_begin(out, sizeof(out));
    lua_player_transition_status_schema(&row);
    status_u64(&row, "open", open);
    status_u64(&row, "peak", peak);
    status_u64(&row, "restore_open", restore_open);
    status_uint(&row, "sites", sites);
    status_uint(&row, "enabled", enabled);
    status_text(&row, "atomic_lease", "0");
    status_text(&row, "generation_exclusion", "0");
    status_text(&row, "faction_exclusion", "0");
    status_text(&row, "early_import_coverage", "0");
    status_text(&row, "raw_pointers", "1");
    if (transition_saved_count && status_fits(&row)) {
        status_uint(&row, "watches", transition_saved_count);
        status_uint(&row, "bound", transition_saved_bound);
        status_u64(&row, "watch_failures", transition_saved_failures);
        status_u64(&row, "import_calls", transition_saved_import_calls);
        status_u64(&row, "prebind", transition_saved_prebind);
        status_uint(&row, "last", transition_saved_last);
        status_u64(&row, "queue_calls", transition_saved_queue_calls);
        status_u64(&row, "queue_returns", transition_saved_queue_returns);
        status_u64(&row, "queue_other", transition_saved_queue_other);
        status_u64(&row, "queue_unknown", transition_saved_queue_unknown);
        status_u64(&row, "queue_failures", transition_saved_queue_failures);
        status_uint(&row, "tickets", transition_saved_tickets_count);
        status_uint(&row, "outstanding", transition_saved_outstanding());
        status_text(&row, "raw_world_coverage", "0");
        status_uint(&row, "watch_rows", transition_saved_watch_rows);
        status_uint(&row, "ticket_rows", transition_saved_ticket_rows);
    }
    if (status_fits(&row)) {
        status_text(&row, "exception_schema", "1");
        status_u64(&row, "direct_calls", transition_direct_calls);
        status_u64(&row, "direct_returns", transition_direct_returns);
        status_u64(&row, "direct_unwinds", transition_direct_unwinds);
        status_text(&row, "queue_exception_cleanup", "0");
    }
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}

/* ---- Rows ---- */

/* gate.player_transition_ticket(n): model ticket row n, after the stop. */
static int lua_player_transition_ticket(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    transition_saved_ticket ticket;
    transition_saved_watch watch;
    if (GetCurrentThreadId() != ui_thread || !transition_saved_count || !isfinite(number) ||
        floor(number) != number || number < 1 || number > TRANSITION_QUEUE_MAX) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&transition_lock);
    int ok = transition_closing && !transition_open && (unsigned)number <= transition_saved_tickets_count &&
             number == transition_saved_ticket_rows + 1;
    if (ok) {
        ticket = transition_saved_tickets[(unsigned)number - 1];
        ok = ticket.watch < transition_saved_count;
        if (ok) {
            watch = transition_saved_watches[ticket.watch];
        }
    }
    ReleaseSRWLockShared(&transition_lock);
    if (!ok) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[768], before[33], after[33];
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 16; i++) {
        before[i * 2] = digits[ticket.bytes[i] >> 4];
        before[i * 2 + 1] = digits[ticket.bytes[i] & 15];
        after[i * 2] = digits[ticket.after[i] >> 4];
        after[i * 2 + 1] = digits[ticket.after[i] & 15];
    }
    before[32] = after[32] = 0;
    status_row row = status_begin(out, sizeof(out));
    status_word(&row, "PLAYER_TRANSITION_TICKET");
    status_text(&row, "schema", "2");
    status_uint(&row, "ticket", (unsigned)number);
    status_uint(&row, "state", ticket.state);
    status_hex64(&row, "saved", watch.saved);
    status_hex64(&row, "runtime", ticket.runtime);
    status_hex_u64(&row, "command", ticket.command);
    status_hex_u64(&row, "agent", ticket.agent);
    status_u64(&row, "enqueue", ticket.event);
    status_u64(&row, "dispatch", ticket.dispatch);
    status_uint(&row, "mode", ticket.mode);
    status_text(&row, "before", before);
    status_text(&row, "after", after);
    status_hex_u64(&row, "image", (uintptr_t)image);
    status_text(&row, "raw_world_coverage", "0");
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        ++transition_saved_ticket_rows;
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
/* gate.player_transition_watch(n): watch n's state at the bind. */
static int lua_player_transition_watch(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    transition_saved_watch watch;
    if (GetCurrentThreadId() != ui_thread || !isfinite(number) || floor(number) != number || number < 1 ||
        number > TRANSITION_WATCH_MAX) {
        p_lua_pushnil(L);
        return 1;
    }
    AcquireSRWLockShared(&transition_lock);
    int ok = number <= transition_saved_bound && number == transition_saved_watch_rows + 1;
    if (ok) {
        watch = transition_saved_watches[(unsigned)number - 1];
    }
    ReleaseSRWLockShared(&transition_lock);
    if (!ok) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_word(&row, "PLAYER_TRANSITION_WATCH");
    status_text(&row, "schema", "2");
    status_uint(&row, "index", (unsigned)number);
    status_hex(&row, "type", watch.initial_type);
    status_text(&row, "macro", watch.macro);
    status_text(&row, "owner", watch.owner);
    status_uint(&row, "generation", (unsigned)((watch.runtime >> 25) & 0xffff));
    status_text(&row, "raw_world_coverage", "0");
    if (status_fits(&row)) {
        const int add = transition_state_format(&watch.initial, 0, status_at(&row), status_room(&row));
        status_counted(&row, add);
    }
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        ++transition_saved_watch_rows;
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
/* gate.player_transition_row(n): n = 0 the ready count; n = 1.. event row n, once, in order. */
static int lua_player_transition_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !transition_started || !isfinite(index) || index < 0 ||
        index > TRANSITION_MAX || floor(index) != index) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned ready = transition_ready();
    if (index == 0) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (index > ready || index != transition_rows + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[TRANSITION_ROW_CAP];
    int n = transition_format(&transition_events[(unsigned)index - 1], (unsigned)index, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    ++transition_rows;
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
