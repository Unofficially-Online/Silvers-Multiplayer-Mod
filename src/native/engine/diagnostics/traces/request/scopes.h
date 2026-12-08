/* Request observer, part: the Agent scopes (declared in diagnostics/traces/request_scope.h). */

/* ---- Agent scopes ---- */

/* Opens a scope at the start of an Agent update; a registered ship's scope gets a record and a snapshot. */
static void request_agent_begin(request_agent_scope *s, unsigned actor, void *agent) {
    memset(s, 0, sizeof(*s));
    if (!request_admit()) {
        return;
    }
    /* Even an excluded or refused scope shadows the parent: its requests never go to the outer ship. */
    s->previous = request_current_agent;
    s->agent = agent;
    s->actor = actor;
    s->tick = stats.issued;
    s->thread = GetCurrentThreadId();
    s->active = 1;
    request_current_agent = s;
    if (actor < 1 || actor > 12) {
        InterlockedIncrement(&request_excluded);
        return;
    }
    request_owner *owner = &request_owners[actor - 1];
    uint64_t saved = 0;
    if (InterlockedCompareExchange(&owner->busy, 1, 0)) {
        InterlockedIncrement(&request_failures);
        return;
    }
    LONG n = InterlockedIncrement(&request_scope_count);
    if (n < 1 || n > (LONG)REQUEST_SCOPE_CAPACITY || !request_agent_identity(actor, agent, &saved)) {
        InterlockedIncrement(&request_failures);
        InterlockedExchange(&owner->busy, 0);
        return;
    }
    if (owner->tick != stats.issued) {
        owner->tick = stats.issued;
        owner->ordinal = 0;
    }
    request_scope_event *e = &request_scopes[n - 1];
    memset(e, 0, sizeof(*e));
    e->tick = stats.issued;
    e->owner = saved;
    e->ordinal = ++owner->ordinal;
    e->actor = actor;
    e->role = request_role();
    e->valid = request_snapshot_read(actor, agent, &e->state[0]);
    if (!e->valid) {
        InterlockedIncrement(&request_failures);
    }
    s->record = (unsigned)n;
}
/* Closes the scope at the end of the same update: the snapshot after, the record ready. */
static void request_agent_end(request_agent_scope *s) {
    if (!s->active) {
        return;
    }
    int balanced = request_current_agent == s && s->thread == GetCurrentThreadId() && s->tick == stats.issued;
    if (!balanced) {
        InterlockedIncrement(&request_failures);
        request_current_agent = NULL;
    } else {
        request_current_agent = s->previous;
    }
    if (!s->record) {
        s->active = 0;
        request_leave();
        return;
    }
    request_scope_event *e = &request_scopes[s->record - 1];
    e->valid &= balanced;
    uint64_t saved = 0;
    e->valid &= solver_identity(s->actor, &saved) && saved == e->owner &&
                request_snapshot_read(s->actor, s->agent, &e->state[1]);
    e->requests = s->requests;
    e->model_same = e->state[0].model == e->state[1].model;
    e->solver_same = e->state[0].solver == e->state[1].solver;
    if (!e->valid) {
        InterlockedIncrement(&request_failures);
    }
    InterlockedExchange(&e->ready, 1);
    InterlockedExchange(&request_owners[s->actor - 1].busy, 0);
    s->active = 0;
    request_leave();
}
