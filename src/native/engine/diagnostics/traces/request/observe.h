/* Request observer, part: one velocity request's record. */

/* ---- The six call sites (product path: the pilot inputs use them too) ---- */

/* A Steering step's request: group 0 angular, 1 linear; axis 0..2. 0 for any other caller. */
static int request_site(uintptr_t caller, unsigned *group, unsigned *axis) {
    static const uintptr_t sites[] = {0xec91cc, 0xec91ee, 0xec9210, 0xec9230, 0xec9252, 0xec9274};
    for (unsigned i = 0; i < 6; i++) {
        if (caller == sites[i]) {
            *group = i / 3;
            *axis = i % 3;
            return 1;
        }
    }
    return 0;
}

/* ---- One request's record ---- */

/* The controller's targets and its two dirty flags. */
static int request_targets(void *self, unsigned char target[48], unsigned char dirty[2]) {
    return read_local((unsigned char *)self + 0x36d8, target, 48) &&
           read_local((unsigned char *)self + 0x3840, dirty, 1) &&
           read_local((unsigned char *)self + 0x3848, dirty + 1, 1);
}
/* The solver's state bytes and gains, the model's state, the Agent's limits, a few configuration words. */
static int request_context(request_event *e, void *solver, void *model, void *agent) {
    static const unsigned offsets[] = {0x1c, 0x1d, 0x22, 0x23, 0x24, 0x31, 0x55b0, 0x118a8, 0xa0d0, 0x163a0};
    unsigned char *p = solver;
    void *config = NULL;
    for (unsigned i = 0; i < 10; i++) {
        if (!read_local(p + offsets[i], e->solver_state + i, 1)) {
            return 0;
        }
    }
    return read_local(p + 0x48, e->solver_state + 12, 4) && read_local(p + 0x50, e->solver_state + 16, 4) &&
           read_local(p + 0xa258, e->gains, 24) && read_local(p + 0x16528, e->gains + 24, 24) &&
           request_model_state(model, e->model_state) &&
           read_local((unsigned char *)agent + 0x340, e->params, sizeof(e->params)) &&
           read_local(X4P(0x6cf1538), &config, 8) && config &&
           read_local((unsigned char *)config + 0x5054, e->configuration, 8) &&
           read_local((unsigned char *)config + 0x5094, e->configuration + 8, 4) &&
           read_local(X4P(0x3d19b15), e->configuration + 12, 1) &&
           read_local(X4P(0x3d19b24), e->configuration + 13, 1);
}
/* Records a fixture ship's request inside its flight and Agent scopes; X4's original always runs once. */
static uintptr_t request_observe_admitted(request_fn original, void *self, double value, int axis,
                                          double epsilon, uintptr_t caller) {
    unsigned group = 0, expected_axis = 0;
    if (!request_site(caller, &group, &expected_axis)) {
        request_agent_scope *scope = request_current_agent;
        if (scope && scope->active && scope->record && scope->tick == stats.issued &&
            scope->thread == GetCurrentThreadId()) {
            request_scope_event *e = &request_scopes[scope->record - 1];
            if (!e->other_requests) {
                e->other_first_caller = caller < 0x6fa9000 ? (unsigned)caller : UINT32_MAX;
            }
            ++e->other_requests;
        }
        InterlockedIncrement(&request_excluded);
        return original(self, value, axis, epsilon);
    }
    solver_scope *flight = solver_current_scope;
    request_agent_scope *agent = request_current_agent;
    if (!flight || flight->kind != 2 || flight->actor < 1 || flight->actor > 12) {
        InterlockedIncrement(&request_excluded);
        return original(self, value, axis, epsilon);
    }
    unsigned char *solver = NULL;
    void *actual_model = NULL, *model_vtable = NULL;
    unsigned owner = 0;
    uint64_t saved = 0;
    int valid = flight->active && flight->thread == GetCurrentThreadId() && flight->tick == stats.issued &&
                agent && agent->active && agent->record && agent->actor == flight->actor &&
                agent->agent == flight->agent && agent->tick == stats.issued &&
                agent->thread == GetCurrentThreadId() &&
                read_local((unsigned char *)flight->agent + 0xf80, &solver, 8) && solver &&
                solver_claim(solver, &owner, &saved) == 1 && owner == flight->actor &&
                request_agent_identity(owner, flight->agent, &saved) &&
                read_local((unsigned char *)flight->agent + 0xf10, &actual_model, 8) &&
                actual_model == flight->self && read_local(actual_model, &model_vtable, 8) &&
                model_vtable == X4P(FLIGHT_ENTRY) - 0x70 && flight->self == flight_samples[owner - 1].model &&
                flight->agent == flight_samples[owner - 1].agent &&
                self == solver + (group ? 0x6a00 : 0x12cd0) && axis == (int)expected_axis &&
                isfinite(value) && isfinite(epsilon);
    if (!valid) {
        InterlockedIncrement(&request_failures);
        return original(self, value, axis, epsilon);
    }
    LONG n = InterlockedIncrement(&request_count);
    if (n < 1 || n > (LONG)REQUEST_CAPACITY) {
        InterlockedIncrement(&request_failures);
        return original(self, value, axis, epsilon);
    }
    request_event *e = &request_events[n - 1];
    memset(e, 0, sizeof(*e));
    e->tick = stats.issued;
    e->owner = saved;
    e->actor = owner;
    e->role = request_role();
    e->caller = caller;
    e->group = group;
    e->axis = (unsigned)axis;
    e->agent_ordinal = request_scopes[agent->record - 1].ordinal;
    e->ordinal = ++agent->requests;
    memcpy(&e->value, &value, 8);
    memcpy(&e->epsilon, &epsilon, 8);
    e->valid = request_targets(self, e->targets[0], e->dirty[0]) &&
               request_context(e, solver, flight->self, flight->agent);
    uintptr_t result = original(self, value, axis, epsilon); /* once, the four arguments unchanged */
    unsigned checked_owner = 0;
    uint64_t checked_saved = 0;
    e->valid &=
            request_targets(self, e->targets[1], e->dirty[1]) &&
            solver_claim(solver, &checked_owner, &checked_saved) == 1 && checked_owner == owner &&
            checked_saved == saved && request_agent_identity(owner, flight->agent, &checked_saved) &&
            checked_saved == saved && read_local((unsigned char *)flight->agent + 0xf10, &actual_model, 8) &&
            actual_model == flight->self && request_current_agent == agent && solver_current_scope == flight;
    if (!e->valid) {
        InterlockedIncrement(&request_failures);
    }
    InterlockedExchange(&e->ready, 1);
    return result;
}
static uintptr_t request_observe(request_fn original, void *self, double value, int axis, double epsilon,
                                 uintptr_t caller) {
    /* Admission comes first, also for calls not observed: the restore closes this lock before it counts.
     * The restore never waits for a native call; the trampoline stays resident. */
    if (!request_admit()) {
        return original(self, value, axis, epsilon);
    }
    uintptr_t result = request_observe_admitted(original, self, value, axis, epsilon, caller);
    request_leave();
    return result;
}
