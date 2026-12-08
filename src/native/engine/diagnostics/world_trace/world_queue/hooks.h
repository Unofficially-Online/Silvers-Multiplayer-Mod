/* World queue, part: the three observers and the entries X4 calls through the thunk page. */

/* ---- Enqueue ---- */

/* AddOrder for a watched object: the order is read before X4's call, never after it. */
static void world_queue_enqueue_observe(world_queue_enqueue_fn original, void *manager, uint64_t runtime,
                                        void *command, uintptr_t caller, void *tls) {
    world_queue_event *e = NULL;
    int index = -1;
    int admitted = world_queue_admit();
    if (admitted) {
        index = world_queue_watch(runtime);
    }
    if (index >= 0) {
        e = world_queue_begin(0, (unsigned)index, caller, tls);
        if (e) {
            uintptr_t expected = 0;
            uint64_t identity = 0;
            e->command = (uintptr_t)command;
            if (!read_local(world_trace_watches[index].object + 8, &identity, 8) || identity != runtime ||
                !read_local(X4P(0x6cf21c8), &expected, 8) || expected != (uintptr_t)manager) {
                e->errors |= 4;
            } else if (!world_queue_command(e, command)) {
                e->errors |= 8;
            }
            /* A receipt only after a full typed copy and exact manager and recipient checks. */
            if (!e->errors) {
                e->enqueue = world_queue_transfer(e, runtime);
                e->receipt_valid = world_queue_receipt_token(e, runtime, 1);
            }
        }
    }
    /* The receipt goes first: the consumer may dispatch before AddOrder returns. */
    world_queue_receipt_begin(e, NULL);
    void *secondary = world_queue_transition_enqueue_begin
                              ? world_queue_transition_enqueue_begin(manager, runtime, command, caller, tls)
                              : NULL;
    original(manager, runtime, command);
    if (world_queue_transition_enqueue_end) {
        world_queue_transition_enqueue_end(secondary);
    }
    /* X4 owns the order now: only the recipient is read again. */
    if (e) {
        uint64_t identity = 0;
        if (!read_local(world_trace_watches[index].object + 8, &identity, 8) || identity != runtime) {
            e->errors |= 4;
        }
    }
    world_queue_end(e);
    if (admitted) {
        world_queue_leave();
    }
}

/* ---- The agent ---- */

/* The watch whose object owns this agent, or -1. */
static int world_queue_agent_watch(void *agent) {
    unsigned char *owner = NULL;
    uint64_t runtime = 0;
    if (!agent || !read_local((unsigned char *)agent + 0xef0, &owner, 8) || !owner ||
        !read_local(owner + 8, &runtime, 8)) {
        return -1;
    }
    int index = world_queue_watch(runtime);
    return index >= 0 && owner == world_trace_watches[index].object ? index : -1;
}
/* The agent's order flags (1 + 12 bytes), read twice. */
static int world_queue_flags(void *agent, unsigned char flags[13]) {
    unsigned char again[13];
    return read_local((unsigned char *)agent + 0xf33, flags, 1) &&
           read_local((unsigned char *)agent + 0xf70, flags + 1, 12) &&
           read_local((unsigned char *)agent + 0xf33, again, 1) &&
           read_local((unsigned char *)agent + 0xf70, again + 1, 12) && !memcmp(flags, again, 13);
}

/* ---- Append ---- */

/* The open dispatch scope this append came from: same thread, agent, record, the forwarder's return. */
static world_queue_dispatch_scope *world_queue_append_scope(void *agent, void *record, uintptr_t caller) {
    world_queue_dispatch_scope *s =
            world_queue_dispatch_tls == TLS_OUT_OF_INDEXES ? NULL : TlsGetValue(world_queue_dispatch_tls);
    if (!s || !s->active || !s->event || s->thread != GetCurrentThreadId() || s->agent != agent ||
        s->event->order_type != WORLD_QUEUE_ORDER_VTABLE || s->event->record != (uintptr_t)record ||
        s->event->command != (uintptr_t)s->command || !s->token || caller != (uintptr_t)(thunk + 2698)) {
        return NULL;
    }
    AcquireSRWLockShared(&world_queue_lock);
    world_queue_lifetime *l = &world_queue_lifetimes[s->token - 1];
    int same = l->state == 2 && l->event == s->token && l->runtime == s->runtime &&
               l->command == (uintptr_t)s->command && l->record == (uintptr_t)record;
    ReleaseSRWLockShared(&world_queue_lock);
    return same ? s : NULL;
}
/* The agent's append of a pending record inside a dispatch; the record must match the enqueued order. */
static void world_queue_append_observe(world_queue_append_fn original, void *agent, void *record,
                                       uintptr_t caller, void *tls) {
    world_queue_event *e = NULL;
    world_trace_event *trace = NULL;
    int index = -1;
    int admitted = world_queue_admit();
    if (admitted) {
        index = world_queue_agent_watch(agent);
    }
    if (index >= 0) {
        world_trace_watch *w = &world_trace_watches[index];
        e = world_queue_begin(1, (unsigned)index, caller, tls);
        if (e) {
            e->record = (uintptr_t)record;
            world_queue_dispatch_scope *scope = world_queue_append_scope(agent, record, caller);
            if (!world_trace_bound || !world_trace_identity(w) || !world_queue_payload(e, record)) {
                e->errors |= 8;
            }
            if (!scope) {
                e->errors |= 32;
            } else {
                e->errors &= ~1u;
                e->caller = 0xeacf66;
                e->caller_source = 1;
                e->dispatch_parent = (uint64_t)(scope->event - world_queue_events) + 1;
                e->enqueue = scope->token;
                e->command = (uintptr_t)scope->command;
                const world_queue_event *source = &world_queue_events[scope->token - 1];
                e->order_type = source->order_type;
                e->related = source->related;
                e->order_size = source->order_size;
                memcpy(e->command_header, source->command_header, 16);
                if (source->saved != e->saved || memcmp(source->payload, e->payload, sizeof(e->payload))) {
                    e->errors |= 64;
                }
                if (++scope->append_count != 1) {
                    e->errors |= 32;
                }
            }
            if (!world_trace_bound || !world_trace_identity(w) ||
                !world_queue_flags(agent, e->flags_before)) {
                e->errors |= 256;
            }
            trace = world_trace_begin_context(WT_PENDING, w->object, NULL, 0, 0, 0, 0, tls);
            if (trace) {
                e->trace_event = (uint64_t)(trace - world_trace_events) + 1;
            } else {
                e->errors |= 128;
            }
        }
    }
    original(agent, record);
    if (e) {
        unsigned char again[WORLD_TRACE_COMMAND_BYTES];
        /* The dispatch deletes the source record only after the append returns. */
        if (!read_local(record, again, sizeof(again)) || memcmp(again, e->payload, sizeof(again))) {
            e->errors |= 64;
        }
        world_trace_end(trace);
        if (trace && trace->errors) {
            e->errors |= 128;
        }
        if (!world_trace_bound || !world_trace_identity(&world_trace_watches[index]) ||
            !world_queue_flags(agent, e->flags_after)) {
            e->errors |= 256;
        }
        world_queue_end(e);
    }
    if (admitted) {
        world_queue_leave();
    }
}

/* ---- Dispatch ---- */

/* The manager hands an order to a watched agent: claim its lifetime, open the append scope, retire it. */
static void world_queue_dispatch_observe(world_queue_dispatch_fn original, void *command, void *agent,
                                         uintptr_t caller, void *tls) {
    world_queue_event *e = NULL;
    world_trace_event *trace = NULL;
    int index = -1;
    int admitted = world_queue_admit();
    if (admitted) {
        index = world_queue_agent_watch(agent);
    }
    world_queue_dispatch_scope scope = {0};
    scope.agent = agent;
    scope.command = command;
    scope.thread = GetCurrentThreadId();
    if (index >= 0) {
        world_trace_watch *w = &world_trace_watches[index];
        e = world_queue_begin(2, (unsigned)index, caller, tls);
        scope.runtime = w->runtime;
        scope.event = e;
        if (e) {
            e->command = (uintptr_t)command;
            if (caller != (uintptr_t)(X4P(0xeacf66))) {
                e->errors |= 1;
            }
            int decoded = world_queue_command(e, command);
            if (!decoded) {
                e->errors |= 8;
            }
            scope.token = world_queue_claim(e, w->runtime);
            e->enqueue = scope.token;
            int same = scope.token && world_queue_command_same(e, &world_queue_events[scope.token - 1]);
            if (!scope.token) {
                e->errors |= 32;
            } else if (!same) {
                e->errors |= 64;
            }
            e->receipt_valid = decoded && same && agent == w->agent && caller == (uintptr_t)(X4P(0xeacf66)) &&
                               world_queue_events[scope.token - 1].receipt_valid &&
                               world_queue_events[scope.token - 1].saved == e->saved &&
                               world_queue_receipt_token(e, w->runtime, 2);
            if (!world_trace_bound || agent != w->agent || !world_trace_identity(w) ||
                !world_queue_flags(agent, e->flags_before)) {
                e->errors |= 256;
            }
            trace = world_trace_begin_context(WT_ORDER, w->object, NULL, 0, 0, 0, 0, tls);
            if (trace) {
                e->trace_event = (uint64_t)(trace - world_trace_events) + 1;
            } else {
                e->errors |= 128;
            }
            scope.active = scope.token && !e->errors;
        }
    }
    /* Every dispatch replaces the scope, traced or not, so an inner call never borrows an outer order. */
    int scoped = world_queue_dispatch_tls != TLS_OUT_OF_INDEXES;
    if (scoped) {
        scope.previous = TlsGetValue(world_queue_dispatch_tls);
        if (!TlsSetValue(world_queue_dispatch_tls, &scope)) {
            scoped = 0;
            if (e) {
                e->errors |= 512;
            }
        }
    } else if (e) {
        e->errors |= 512;
    }
    unsigned previous_active = scope.previous ? scope.previous->active : 0;
    if (!scoped && scope.previous) {
        scope.previous->active = 0;
    }
    void *receipt = world_queue_receipt_begin(e, agent);
    void *secondary = world_queue_transition_dispatch_begin
                              ? world_queue_transition_dispatch_begin(command, agent, caller, tls)
                              : NULL;
    original(command, agent);
    if (world_queue_transition_dispatch_end) {
        world_queue_transition_dispatch_end(secondary, command, agent);
    }
    if (!scoped && scope.previous) {
        scope.previous->active = previous_active;
    }
    if (scoped && (!TlsSetValue(world_queue_dispatch_tls, scope.previous))) {
        if (e) {
            e->errors |= 512;
        } else if (admitted) {
            InterlockedIncrement64(&world_queue_failures);
        }
    }
    if (e) {
        world_queue_event after = {0};
        /* X4 destroys the order only after this call site, so it can still be read. */
        if (!world_queue_command(&after, command) || !world_queue_command_same(e, &after)) {
            e->errors |= 64;
            e->receipt_valid = 0;
        }
        if (!world_queue_receipt_token(e, world_trace_watches[index].runtime, 2)) {
            e->errors |= 16;
            e->receipt_valid = 0;
        }
        if (!world_trace_bound || !world_trace_identity(&world_trace_watches[index]) ||
            !world_queue_flags(agent, e->flags_after)) {
            e->errors |= 256;
        }
        world_trace_end(trace);
        if (trace && trace->errors) {
            e->errors |= 128;
        }
        if (!world_queue_retire(e, world_trace_watches[index].runtime)) {
            e->errors |= 16;
            e->receipt_valid = 0;
        }
        world_queue_end(e);
        if (world_queue_model_end) {
            world_queue_event copy = *e;
            copy.receipt_index = (unsigned)(e - world_queue_events) + 1;
            world_queue_model_end(receipt, &copy, agent);
        }
    }
    if (admitted) {
        world_queue_leave();
    }
}

/* ---- Entries called by X4 ---- */

/* X4's TLS block of this thread (TEB's TLS slot 0), or NULL. */
static void *world_queue_tls(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots ? slots[0] : NULL;
}
static void world_queue_enqueue(void *manager, uint64_t runtime, void *command) {
    world_queue_enqueue_observe((world_queue_enqueue_fn)(thunk + 2560), manager, runtime, command,
                                (uintptr_t)__builtin_return_address(0), world_queue_tls());
}
static void world_queue_append(void *agent, void *record) {
    world_queue_append_observe((world_queue_append_fn)(thunk + 2624), agent, record,
                               (uintptr_t)__builtin_return_address(0), world_queue_tls());
}
static void world_queue_dispatch(void *command, void *agent) {
    world_queue_dispatch_observe((world_queue_dispatch_fn)(thunk + 2688), command, agent,
                                 (uintptr_t)__builtin_return_address(0), world_queue_tls());
}
