/* World queue, part: an event's begin and end, reading an order, and the ledger of order lifetimes.
 * The error bits of an event: 1 caller, 2 TLS, 4 recipient, 8 decode, 16 lifetime, 32 append scope,
 * 64 changed, 128 phase or trace, 256 agent flags, 512 dispatch scope. */

/* ---- An event's begin and end ---- */

/* Claims the next event: caller, the thread's clocks and RNG word, the phase sample, the source. */
static world_queue_event *world_queue_begin(unsigned kind, unsigned index, uintptr_t caller, void *tls) {
    LONG64 ordinal = InterlockedIncrement64(&world_queue_count);
    if (ordinal > WORLD_QUEUE_MAX) {
        InterlockedIncrement64(&world_queue_dropped);
        return NULL;
    }
    world_queue_event *e = &world_queue_events[ordinal - 1];
    e->kind = kind;
    e->saved = world_trace_watches[index].saved;
    e->raw_caller = caller;
    e->tick = stats.issued;
    e->boot = boot_phase;
    e->thread = GetCurrentThreadId();
    e->ui = e->thread == ui_thread;
    e->enter = (uint64_t)InterlockedIncrement64(&world_queue_order);
    if (caller >= (uintptr_t)image && caller < (uintptr_t)(X4P(0x6fa9000))) {
        e->caller = (unsigned)(X4R(caller));
    } else {
        e->errors |= 1;
        e->caller_source = 2;
    }
    if (!tls || !read_local((unsigned char *)tls + 0x300, &e->time, 8) ||
        !read_local((unsigned char *)tls + 0x314, &e->view, 4) ||
        !read_local((unsigned char *)tls + 0x318, &e->rng, 8)) {
        e->errors |= 2;
    }
    if (world_queue_phase_verified) {
        ULONGLONG now = GetTickCount64();
        if (!world_queue_phase_read(read_local, tls, &e->phase) || e->phase.tls_time != e->time ||
            e->phase.view != e->view) {
            e->errors |= 128;
        }
        e->phase.elapsed = now >= boot_started ? now - boot_started : UINT64_MAX;
        e->phase.main = e->thread == main_thread;
        e->phase.eligible = world_queue_early_context(&e->phase, now);
    }
    world_queue_source(e);
    return e;
}
static void world_queue_end(world_queue_event *e) {
    if (!e) {
        return;
    }
    e->leave = (uint64_t)InterlockedIncrement64(&world_queue_order);
    if (e->errors) {
        InterlockedIncrement64(&world_queue_failures);
    }
    InterlockedExchange(&e->complete, 1);
}

/* ---- Reading an order ---- */

/* A FlightPoint record, copied twice; its reference as a saved ID. */
static int world_queue_payload(world_queue_event *e, const void *record) {
    unsigned char again[WORLD_TRACE_COMMAND_BYTES];
    uintptr_t vtable;
    uint64_t runtime;
    if (!read_local(record, e->payload, sizeof(e->payload)) || !read_local(record, again, sizeof(again)) ||
        memcmp(e->payload, again, sizeof(again))) {
        return 0;
    }
    memcpy(&vtable, e->payload, 8);
    memcpy(&runtime, e->payload + 0x10, 8);
    if (vtable != (uintptr_t)(X4P(0x2c4f578))) {
        return 0;
    }
    e->payload_type = (unsigned)(X4R(vtable));
    e->reference = runtime ? world_identity_lookup(runtime) : 0;
    return !runtime || e->reference;
}
/* One of the six known order types, decoded and read twice; 0 for any other type. */
static int world_queue_command(world_queue_event *e, void *command) {
    uintptr_t vtable = 0;
    uint64_t related = 0, related_again = 0;
    unsigned char again[16];
    if (!read_local(command, &vtable, 8)) {
        return 0;
    }
    if (vtable >= (uintptr_t)image && vtable < (uintptr_t)(X4P(0x6fa9000))) {
        e->order_type = (unsigned)(X4R(vtable));
    }
    if (e->order_type != WORLD_QUEUE_ORDER_VTABLE && e->order_type != WORLD_QUEUE_ABORT_VTABLE &&
        e->order_type != WORLD_QUEUE_ROLL_VTABLE && e->order_type != WORLD_QUEUE_ROTATION_VTABLE &&
        e->order_type != WORLD_QUEUE_POSITION_VTABLE && e->order_type != WORLD_QUEUE_MODEL_VTABLE) {
        return 0;
    }
    e->command = (uintptr_t)command;
    e->order_size = e->order_type == WORLD_QUEUE_ORDER_VTABLE ? 0xb0 : 0x10;
    if (!read_local(command, e->command_header, 16)) {
        return 0;
    }
    if (e->order_type == WORLD_QUEUE_ORDER_VTABLE) {
        e->record = e->command + 0x10;
        if (!world_queue_payload(e, (void *)e->record) ||
            !read_local((unsigned char *)command + 0xa0, &related, 8) ||
            !read_local((unsigned char *)command + 0xa0, &related_again, 8) || related_again != related) {
            return 0;
        }
    } else if (e->order_type == WORLD_QUEUE_ABORT_VTABLE) {
        memcpy(&related, e->command_header + 8, 8);
    } else if (e->order_type == WORLD_QUEUE_MODEL_VTABLE) {
        uint32_t mode;
        memcpy(&mode, e->command_header + 8, 4);
        e->order_value = mode;
        if (mode > 6) {
            return 0;
        }
    } else {
        e->order_value = e->command_header[8];
        if (e->order_value > 1) {
            return 0;
        }
    }
    e->related = related ? world_identity_lookup(related) : 0;
    return (!related || e->related) && !memcmp(e->command_header, &vtable, 8) &&
           read_local(command, again, 16) && !memcmp(e->command_header, again, 16);
}
/* Two decoded orders are the same order. */
static int world_queue_command_same(const world_queue_event *a, const world_queue_event *b) {
    return a->order_type == b->order_type && a->order_size == b->order_size &&
           a->order_value == b->order_value && a->related == b->related && a->reference == b->reference &&
           a->payload_type == b->payload_type && !memcmp(a->command_header, b->command_header, 16) &&
           !memcmp(a->payload, b->payload, sizeof(a->payload));
}

/* ---- The lifetime ledger ---- */

/* Enqueue: the order now belongs to the manager. The token is the event's number; 0 if the order is live. */
static unsigned world_queue_transfer(world_queue_event *e, uint64_t runtime) {
    unsigned token = (unsigned)(e - world_queue_events) + 1;
    AcquireSRWLockExclusive(&world_queue_lock);
    for (unsigned i = 0; i < WORLD_QUEUE_MAX; i++) {
        if (world_queue_lifetimes[i].state && world_queue_lifetimes[i].state != 3 &&
            world_queue_lifetimes[i].command == e->command) {
            ReleaseSRWLockExclusive(&world_queue_lock);
            e->errors |= 16;
            return 0;
        }
    }
    world_queue_lifetimes[token - 1] = (world_queue_lifetime){e->command, e->record, runtime, token, 1};
    ReleaseSRWLockExclusive(&world_queue_lock);
    return token;
}
/* Dispatch: claims exactly one transferred lifetime of the same order and runtime ID. */
static unsigned world_queue_claim(world_queue_event *e, uint64_t runtime) {
    unsigned token = 0;
    AcquireSRWLockExclusive(&world_queue_lock);
    for (unsigned i = 0; i < WORLD_QUEUE_MAX; i++) {
        world_queue_lifetime *l = &world_queue_lifetimes[i];
        if (l->command != e->command || l->state == 0 || l->state == 3) {
            continue;
        }
        if (l->state != 1 || l->runtime != runtime || token) {
            e->errors |= 16;
            token = 0;
            break;
        }
        token = l->event;
    }
    if (token) {
        world_queue_lifetime *l = &world_queue_lifetimes[token - 1];
        l->state = 2;
        e->command = l->command;
    }
    ReleaseSRWLockExclusive(&world_queue_lock);
    return token;
}
/* The event's lifetime is still in this state, for this order and runtime ID. */
static int world_queue_receipt_token(const world_queue_event *e, uint64_t runtime, unsigned state) {
    if (!e->enqueue || e->enqueue > WORLD_QUEUE_MAX) {
        return 0;
    }
    AcquireSRWLockShared(&world_queue_lock);
    const world_queue_lifetime *l = &world_queue_lifetimes[e->enqueue - 1];
    int same = l->event == e->enqueue && l->state == state && l->runtime == runtime &&
               l->command == e->command && l->record == e->record;
    ReleaseSRWLockShared(&world_queue_lock);
    return same;
}
/* After the dispatch: the claimed lifetime ends. */
static int world_queue_retire(const world_queue_event *e, uint64_t runtime) {
    if (!e->enqueue || e->enqueue > WORLD_QUEUE_MAX) {
        return 0;
    }
    AcquireSRWLockExclusive(&world_queue_lock);
    world_queue_lifetime *l = &world_queue_lifetimes[e->enqueue - 1];
    int same = l->event == e->enqueue && l->state == 2 && l->runtime == runtime && l->command == e->command &&
               l->record == e->record;
    if (!same) {
        InterlockedIncrement64(&world_queue_failures);
    } else {
        l->state = 3;
    }
    ReleaseSRWLockExclusive(&world_queue_lock);
    return same;
}

/* ---- The receipt for an observer ---- */

/* Hands the model observer a copy of the event before X4's call: the observer's token, or NULL. */
static void *world_queue_receipt_begin(world_queue_event *e, void *agent) {
    if (!e || !world_queue_model_begin) {
        return NULL;
    }
    world_queue_event copy = *e;
    copy.receipt_index = (unsigned)(e - world_queue_events) + 1;
    return world_queue_model_begin(&copy, agent);
}
