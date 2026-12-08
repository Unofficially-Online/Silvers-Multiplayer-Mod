/* Transition queue: tickets for the watched ship's model commands, from queueing through dispatch.
 * A controller change finishes only when the pathing manager applies the queued model, steps later.
 * Use it with the transition observer's saved watch in the get-up fixture.
 * Turn on: native_gate_player_transition_manifest with the observer (fixture key and diagnostic, both off).
 * Limits: at most 256 tickets. A ticket is our record of a copy, never a lease on X4's command.
 * History: docs/native/history/transition_queue.md */

/* Entry points (callers in diagnostics/transitions/ unless named).
 *   transition_saved_enqueue_begin/_end(...)    diagnostics/world_trace/world_queue.h: around each enqueue
 *   transition_saved_dispatch_begin/_end(...)   world_queue.h: around each applied model command
 *   transition_model_copy_read(read, c, b, m)   transition_prebind.h: copy and decode a model command
 *   transition_saved_outstanding()              diagnostics/transitions/lua/transition_lua.h: tickets not yet complete
 * The four begin/end functions are put into world_queue.h's hooks by transition_hooks.h. The tickets are
 * private to the saved watch: they never make world trace rows or change what the world trace accepts. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_transition_manifest   excluded fixture key: the saved watch the tickets belong to
 *   Stop reason: none. Status: the observer's rows (diagnostics/transitions/lua/transition_lua.h). */

/* ---- The ticket ledger ---- */

#define TRANSITION_QUEUE_MAX 256u
/* One model command of a watched ship; state 3 once it was applied. */
typedef struct {
    uint64_t runtime, event;
    uintptr_t command, agent;
    unsigned state, watch, mode;
    uint64_t dispatch;
    unsigned char bytes[16], after[16];
} transition_saved_ticket;
/* Under transition_lock; the counters are interlocked. */
static transition_saved_ticket transition_saved_tickets[TRANSITION_QUEUE_MAX];
static unsigned transition_saved_tickets_count;
static LONG64 transition_saved_queue_calls, transition_saved_queue_returns, transition_saved_queue_other,
        transition_saved_queue_unknown;
static LONG64 transition_saved_queue_failures;
/* A queue hook's scope: 1 when the observer runs; every admit has its leave. */
static int transition_saved_queue_admit(void) {
    AcquireSRWLockExclusive(&transition_lock);
    int ok = transition_saved_count && transition_enabled && !transition_closing && stats.active &&
             stats.issued <= transition_saved_last;
    if (ok) {
        ++transition_saved_queue_calls;
        if (++transition_open > transition_peak) {
            transition_peak = transition_open;
        }
    }
    ReleaseSRWLockExclusive(&transition_lock);
    return ok;
}
static void transition_saved_queue_leave(void) {
    AcquireSRWLockExclusive(&transition_lock);
    ++transition_saved_queue_returns;
    if (transition_open <= 0) {
        ++transition_failures;
    } else {
        --transition_open;
    }
    ReleaseSRWLockExclusive(&transition_lock);
}

/* ---- Lookup ---- */

/* The bound watch with this runtime ID. */
static int transition_saved_runtime(uint64_t runtime, transition_saved_watch *out) {
    int index = -1;
    AcquireSRWLockExclusive(&transition_lock);
    for (unsigned i = 0; i < transition_saved_count; i++) {
        if (runtime && transition_saved_watches[i].runtime == runtime) {
            if (!transition_saved_bound) {
                ++transition_saved_prebind;
                break;
            }
            if (index >= 0 || transition_saved_watches[i].imports != 1 || transition_saved_failures) {
                index = -2;
                break;
            }
            index = (int)i;
            *out = transition_saved_watches[i];
        }
    }
    ReleaseSRWLockExclusive(&transition_lock);
    return index;
}

/* ---- The model copy ---- */

/* 1 a model command, 0 another class of the image (excluded), -1 unreadable or not a valid model. */
static int transition_model_copy_read(transition_reader read, void *command, unsigned char bytes[16],
                                      unsigned *mode) {
    uintptr_t type, copied;
    unsigned char again[16];
    if (!read(command, &type, 8) || type < (uintptr_t)image || type >= (uintptr_t)(X4P(0x6fa9000))) {
        return -1;
    }
    if (type != (uintptr_t)(X4P(WORLD_QUEUE_MODEL_VTABLE))) {
        return 0;
    }
    if (!read(command, bytes, 16) || !read(command, again, 16) || memcmp(bytes, again, 16)) {
        return -1;
    }
    memcpy(&copied, bytes, 8);
    if (copied != type) {
        return -1;
    }
    memcpy(mode, bytes + 8, 4);
    return *mode <= 6 ? 1 : -1;
}
static int transition_model_copy(void *command, unsigned char bytes[16], unsigned *mode) {
    return transition_model_copy_read(read_local, command, bytes, mode);
}
#include "diagnostics/transitions/transition_prebind.h"
#include "diagnostics/transitions/transition_queue_diag.h"

/* ---- Enqueue ---- */

/* Before X4 queues a model command: a ticket when it is a watched ship's; the scope for the end hook. */
static void *transition_saved_enqueue_begin(void *manager, uint64_t runtime, void *command, uintptr_t caller,
                                            void *tls) {
    (void)tls;
    if (!transition_saved_queue_admit()) {
        return NULL;
    }
    void *early = transition_prebind_enqueue(read_local, manager, runtime, command, caller);
    transition_diag_capture(read_local, 1, command, manager, runtime, caller);
    if (early) {
        return early;
    }
    transition_saved_watch w;
    int index = transition_saved_runtime(runtime, &w);
    if (index < 0) {
        InterlockedIncrement64(index == -2 ? &transition_saved_queue_failures
                                           : &transition_saved_queue_unknown);
        return (void *)1;
    }
    unsigned char bytes[16] = {0};
    unsigned mode = 0;
    int decoded = transition_model_copy(command, bytes, &mode);
    if (!decoded) {
        InterlockedIncrement64(&transition_saved_queue_other);
        return (void *)1;
    }
    transition_event *e = transition_begin(TR_MODEL_ENQUEUE, caller);
    if (!e) {
        InterlockedIncrement64(&transition_saved_queue_failures);
        return (void *)1;
    }
    uintptr_t expected = 0;
    e->arg = mode;
    if (decoded != 1 || !transition_read((void *)w.object, NULL, &e->before) ||
        !read_local(X4P(0x6cf21c8), &expected, 8) || expected != (uintptr_t)manager) {
        e->errors |= 32;
    }
    if (!e->errors) {
        AcquireSRWLockExclusive(&transition_lock);
        unsigned n = transition_saved_tickets_count;
        for (unsigned i = 0; i < n; i++) {
            if (transition_saved_tickets[i].command == (uintptr_t)command &&
                transition_saved_tickets[i].state != 3) {
                e->errors |= 16;
            }
        }
        if (n >= TRANSITION_QUEUE_MAX) {
            e->errors |= 16;
        }
        if (!e->errors) {
            transition_saved_ticket *ticket = &transition_saved_tickets[n];
            *ticket = (transition_saved_ticket){.runtime = runtime,
                                                .event = transition_index(e),
                                                .command = (uintptr_t)command,
                                                .agent = w.agent,
                                                .state = 1,
                                                .watch = (unsigned)index,
                                                .mode = mode};
            memcpy(ticket->bytes, bytes, 16);
            ++transition_saved_tickets_count;
            e->queue = e->enqueue = n + 1;
            e->queue_valid = 1;
        }
        ReleaseSRWLockExclusive(&transition_lock);
    }
    transition_links(e);
    transition_end(e);
    /* the ticket is complete before X4's own call takes the command */
    return (void *)1;
}
static void transition_saved_enqueue_end(void *scope) {
    if (scope == &transition_prebind) {
        transition_prebind_ack();
    }
    if (scope) {
        transition_saved_queue_leave(); /* no native input access */
    }
}

/* ---- Dispatch ---- */

/* Before X4 applies a queued model command: its ticket moves on. */
static void *transition_saved_dispatch_begin(void *command, void *agent, uintptr_t caller, void *tls) {
    (void)tls;
    if (!transition_saved_queue_admit()) {
        return NULL;
    }
    transition_prebind_dispatch(command);
    transition_diag_capture(read_local, 2, command, agent, 0, caller);
    transition_saved_ticket ticket = {0};
    unsigned number = 0, matches = 0;
    AcquireSRWLockShared(&transition_lock);
    for (unsigned i = 0; i < transition_saved_tickets_count; i++) {
        if (transition_saved_tickets[i].command == (uintptr_t)command &&
            transition_saved_tickets[i].state != 3) {
            ticket = transition_saved_tickets[i];
            number = i + 1;
            ++matches;
        }
    }
    ReleaseSRWLockShared(&transition_lock);
    transition_saved_watch w;
    int index = -1;
    if (matches == 1 && transition_saved_copy(ticket.watch, &w)) {
        index = (int)ticket.watch;
    } else {
        uintptr_t object = 0;
        uint64_t runtime = 0;
        if (read_local((unsigned char *)agent + 0xef0, &object, 8) &&
            transition_read_offset(read_local, object, 8, &runtime, 8)) {
            index = transition_saved_runtime(runtime, &w);
        }
    }
    if (index < 0 && !matches) {
        InterlockedIncrement64(index == -2 ? &transition_saved_queue_failures
                                           : &transition_saved_queue_unknown);
        return (void *)1;
    }
    unsigned char bytes[16] = {0};
    unsigned mode = 0;
    int decoded = transition_model_copy(command, bytes, &mode);
    if (!decoded && !matches) {
        InterlockedIncrement64(&transition_saved_queue_other);
        return (void *)1;
    }
    transition_event *e = transition_begin(TR_MODEL_DISPATCH, caller);
    if (!e) {
        InterlockedIncrement64(&transition_saved_queue_failures);
        return (void *)1;
    }
    e->arg = mode;
    e->queue = e->enqueue = number;
    if (index < 0 || matches != 1 || decoded != 1 || !transition_prebind_ticket_good(number) ||
        caller != (uintptr_t)(X4P(0xeacf66)) || !transition_read((void *)w.object, NULL, &e->before) ||
        e->before.agent != (uintptr_t)agent || ticket.runtime != w.runtime ||
        ticket.agent != (uintptr_t)agent || memcmp(ticket.bytes, bytes, 16) || ticket.state != 1 ||
        !ticket.event || ticket.event > TRANSITION_MAX || ticket.event > (uint64_t)transition_count) {
        e->errors |= 32;
    }
    if (!e->errors) {
        transition_event *source = &transition_events[ticket.event - 1];
        if (!InterlockedCompareExchange(&source->complete, 0, 0) || source->errors || !source->queue_valid ||
            !transition_same_ship(&source->before, &e->before) ||
            source->before.controller != e->before.controller) {
            e->errors |= 16;
        } else {
            e->transfer = source->transfer;
            e->publication = source->publication;
        }
        AcquireSRWLockExclusive(&transition_lock);
        if (memcmp(&ticket, &transition_saved_tickets[number - 1], sizeof(ticket))) {
            e->errors |= 16;
        }
        if (!e->errors) {
            transition_saved_tickets[number - 1].state = 2;
            transition_saved_tickets[number - 1].dispatch = transition_index(e);
            e->queue_valid = 1;
        }
        ReleaseSRWLockExclusive(&transition_lock);
    }
    return e;
}
static void transition_saved_dispatch_end(void *scope, void *command, void *agent) {
    if (!scope) {
        return;
    }
    if (scope != (void *)1) {
        transition_event *e = scope;
        unsigned char bytes[16] = {0};
        unsigned mode = 0;
        if (!e->queue_valid || transition_model_copy(command, bytes, &mode) != 1 || mode != e->arg ||
            !transition_read((void *)e->before.object, NULL, &e->after) ||
            !transition_same_ship(&e->before, &e->after) || e->after.agent != (uintptr_t)agent ||
            e->after.controller != e->before.controller) {
            e->errors |= 32;
            e->queue_valid = 0;
        }
        AcquireSRWLockExclusive(&transition_lock);
        if (e->queue_valid && e->enqueue && e->enqueue <= transition_saved_tickets_count) {
            transition_saved_ticket *ticket = &transition_saved_tickets[e->enqueue - 1];
            if (ticket->state != 2 || ticket->runtime != e->after.runtime ||
                ticket->agent != (uintptr_t)agent || ticket->command != (uintptr_t)command ||
                memcmp(ticket->bytes, bytes, 16)) {
                e->errors |= 16;
                e->queue_valid = 0;
            } else {
                memcpy(ticket->after, bytes, 16);
                ticket->state = 3;
            }
        } else {
            e->errors |= 16;
            e->queue_valid = 0;
        }
        ReleaseSRWLockExclusive(&transition_lock);
        transition_end(e);
    }
    transition_saved_queue_leave();
}

/* ---- Outstanding ---- */

static unsigned transition_saved_outstanding(void) {
    unsigned count = 0;
    AcquireSRWLockShared(&transition_lock);
    for (unsigned i = 0; i < transition_saved_tickets_count; i++) {
        if (transition_saved_tickets[i].state != 3) {
            ++count;
        }
    }
    ReleaseSRWLockShared(&transition_lock);
    return count;
}
