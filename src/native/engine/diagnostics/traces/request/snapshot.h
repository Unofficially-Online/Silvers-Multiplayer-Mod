/* Request observer, part: admission, and the identity checks and snapshots of a ship's Agent. */

/* ---- Admission ---- */

static int request_admit(void) {
    int admitted = 0;
    /* path_lean: an observer not installed or closing admits nothing, so learn that without the lock. */
    if (lean_mode && (!*(volatile int *)&request_installed || *(volatile int *)&request_closing)) {
        return 0;
    }
    AcquireSRWLockExclusive(&request_admission_lock);
    if (request_installed && !request_closing && stats.active && boot_phase == 3) {
        ++request_open;
        if (request_open > request_peak) {
            request_peak = request_open;
        }
        admitted = 1;
    }
    ReleaseSRWLockExclusive(&request_admission_lock);
    return admitted;
}
static void request_leave(void) {
    AcquireSRWLockExclusive(&request_admission_lock);
    if (request_open > 0) {
        --request_open;
    } else {
        InterlockedIncrement(&request_failures);
    }
    ReleaseSRWLockExclusive(&request_admission_lock);
}
static unsigned request_role(void) {
    DWORD thread = GetCurrentThreadId();
    return thread == ui_thread ? 1 : thread == main_thread ? 2 : 3;
}

/* ---- Snapshots ---- */

/* The Steering model's state words; an absent model reads as zeros. */
static int request_model_state(void *model, unsigned char out[16]) {
    memset(out, 0, 16);
    return !model || (read_local((unsigned char *)model + 0x68, out, 4) &&
                      read_local((unsigned char *)model + 0xa8, out + 4, 3) &&
                      read_local((unsigned char *)model + 0xac, out + 8, 8));
}
/* One path queue, copied twice and compared; the bounds read again after the copy to catch a race. */
static int request_queue_copy(int (*reader)(const void *, void *, size_t), void *header, request_snapshot *s,
                              unsigned which) {
    uintptr_t bounds[3], again[3];
    unsigned char verify[REQUEST_QUEUE_CAPACITY * 0x90];
    if (which > 1 || !reader(header, bounds, 24) || bounds[1] < bounds[0] || bounds[2] < bounds[1] ||
        (bounds[0] && (bounds[0] < 0x10000 || bounds[0] % 16)) || (!bounds[0] && bounds[2]) ||
        (bounds[1] - bounds[0]) % 0x90 || (bounds[2] - bounds[0]) % 0x90) {
        return 0;
    }
    uintptr_t count = (bounds[1] - bounds[0]) / 0x90, capacity = (bounds[2] - bounds[0]) / 0x90;
    if (count > REQUEST_QUEUE_CAPACITY || capacity > 65536) {
        return 0;
    }
    size_t bytes = count * 0x90;
    if (bytes && (!reader((void *)bounds[0], s->queue[which], bytes) ||
                  !reader((void *)bounds[0], verify, bytes) || memcmp(s->queue[which], verify, bytes))) {
        return 0;
    }
    if (!reader(header, again, 24) || memcmp(bounds, again, 24)) {
        return 0;
    }
    s->queue_count[which] = (unsigned)count;
    s->queue_capacity[which] = (unsigned)capacity;
    memcpy(s->queue_bounds[which], bounds, sizeof(bounds));
    for (unsigned i = 0; i < count; i++) {
        unsigned char *row = s->queue[which] + i * 0x90;
        uintptr_t vtable, resource;
        uint64_t runtime, saved;
        memcpy(&vtable, row, 8);
        memcpy(&runtime, row + 0x10, 8);
        memcpy(&resource, row + 0x18, 8);
        if (vtable < (uintptr_t)image || vtable >= (uintptr_t)(X4P(0x6fa9000))) {
            return 0;
        }
        uint64_t rva = X4R(vtable), present = resource != 0;
        saved = runtime ? world_identity_lookup(runtime) : 0;
        if (runtime && !saved) {
            ++s->unknown_refs;
        }
        s->resource_refs += resource != 0;
        memcpy(row, &rva, 8);
        memcpy(row + 0x10, &saved, 8);
        memcpy(row + 0x18, &present, 8);
    }
    return 1;
}
/* The ship's controller, owner and Agent all name each other, and no other actor holds the ship. */
static int request_agent_identity(unsigned actor, void *agent, uint64_t *saved) {
    void *controller = NULL, *owner = NULL, *back = NULL;
    if (actor < 1 || actor > 12 || !agent_identity(actor - 1, agent) || !solver_identity(actor, saved) ||
        !read_local((unsigned char *)actor_components[actor - 1] + 0x200, &controller, 8) ||
        !read_local((unsigned char *)controller + 0x28, &owner, 8) || owner != actor_components[actor - 1] ||
        !read_local((unsigned char *)controller + 0x40, &back, 8) || back != agent ||
        !read_local((unsigned char *)agent + 0xef0, &owner, 8) || owner != actor_components[actor - 1]) {
        return 0;
    }
    for (unsigned i = 0; i < 12; i++) {
        if (i + 1 != actor && actor_components[i] && actor_components[i] == owner) {
            return 0;
        }
    }
    return owner != player_observer_object;
}
/* The Agent's banks, limits, model, solver and both queues, between two identity checks. */
static int request_snapshot_read(unsigned actor, void *agent, request_snapshot *s) {
    unsigned char *a = agent;
    void *component = NULL, *model_owner = NULL;
    uintptr_t vtable = 0;
    uint64_t saved = 0;
    if (!request_agent_identity(actor, agent, &saved) || !read_local(a + 0xef0, &component, 8) ||
        component != actor_components[actor - 1] || !read_local(X4P(0x38f4ee4), &s->read_bank, 4) ||
        !read_local(X4P(0x2f4b6f4), &s->write_bank, 4) || s->read_bank > 1 || s->write_bank > 1 ||
        s->read_bank + s->write_bank != 1 || !read_local(a + 0xf10, &s->model, 8) ||
        !read_local(a + 0xf80, &s->solver, 8) || !read_local(a + 0xad0, s->banks, sizeof(s->banks)) ||
        !read_local(a + 0x340, s->params, sizeof(s->params))) {
        return 0;
    }
    s->model_present = s->model != NULL;
    s->solver_present = s->solver != NULL;
    if (s->model) {
        if (!read_local(s->model, &vtable, 8) ||
            !read_local((unsigned char *)s->model + 0x10, &model_owner, 8) || model_owner != agent ||
            vtable < (uintptr_t)image || vtable >= (uintptr_t)(X4P(0x6fa9000))) {
            return 0;
        }
        s->model_rva = (unsigned)(X4R(vtable));
        /* Another model class's fields are not read as Steering's. */
        if (s->model_rva == FLIGHT_ENTRY - 0x70 && !request_model_state(s->model, s->model_state)) {
            return 0;
        }
    }
    if (!request_queue_copy(read_local, a + 0x6a8, s, 0) ||
        !request_queue_copy(read_local, a + 0x6c0, s, 1)) {
        return 0;
    }
    for (unsigned i = 0; i < 2; i++) {
        uintptr_t recheck[3];
        if (!read_local(a + (i ? 0x6c0 : 0x6a8), recheck, sizeof(recheck)) ||
            memcmp(recheck, s->queue_bounds[i], sizeof(recheck))) {
            return 0;
        }
    }
    unsigned read, write;
    return read_local(X4P(0x38f4ee4), &read, 4) && read_local(X4P(0x2f4b6f4), &write, 4) &&
           read == s->read_bank && write == s->write_bank && request_agent_identity(actor, agent, &saved);
}
