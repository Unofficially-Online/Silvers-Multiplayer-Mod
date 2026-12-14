/* Registry creation, part: the four identity edges of the selected ship. */

/* ---- Identity edges ---- */

/* Only a read fault at one of Find's own registry loads is recovered; anything else reaches the creation
 * trace's __finally. */
static LONG registry_creation_query_filter(const EXCEPTION_POINTERS *p) {
    if (!p || !p->ExceptionRecord || !p->ContextRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const EXCEPTION_RECORD *r = p->ExceptionRecord;
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r->NumberParameters < 2 ||
        r->ExceptionInformation[0] != 0 ||
        (uintptr_t)r->ExceptionAddress != (uintptr_t)p->ContextRecord->Rip) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    uintptr_t pc = (uintptr_t)r->ExceptionAddress, base = (uintptr_t)image;
    return pc == X4B(base, 0xceda1) || pc == X4B(base, 0xcedcb) || pc == X4B(base, 0xcedd8) ||
                           pc == X4B(base, 0xcedfc)
                   ? EXCEPTION_EXECUTE_HANDLER
                   : EXCEPTION_CONTINUE_SEARCH;
}
static void *registry_creation_query(snapshot_find_fn find, void *map, uint64_t runtime, unsigned *fault) {
    void *result = NULL;
    __try {
        result = find(map, runtime, 4);
    } __except (registry_creation_query_filter(GetExceptionInformation())) {
        *fault = 1;
    }
    return result;
}
static void registry_creation_identity_read(registry_creation_identity_record *r, const creation_token *t,
                                            snapshot_find_fn find, void *map) {
    r->object = t->object;
    r->runtime = t->runtime;
    r->owner = t->true_owner;
    if (!find || !map || !read_local(X4P(X4_RVA_UNIVERSE_ID_MAP), &r->map_before, 8) ||
        r->map_before != (uintptr_t)map) {
        r->lookup = 4;
        r->error |= RC_LOOKUP;
        return;
    }
    unsigned fault = 0;
    void *first = registry_creation_query(find, map, t->runtime, &fault);
    r->lookup_first = (uintptr_t)first;
    if (fault) {
        r->lookup = 5;
        r->error |= RC_LOOKUP;
        return;
    }
    r->lookup = !first ? 1 : first != (void *)(uintptr_t)t->object ? 3 : 2;
    registry_origin_identity_capture(&r->presence, (void *)(uintptr_t)t->object, t->runtime);
    const char *why = NULL;
    if (r->presence.stable != 1 || r->presence.first.object_state != PRESENCE_PRESENT ||
        r->presence.first.type != 0x2b99a88 || r->presence.first.owner_state != PRESENCE_PRESENT ||
        r->presence.first.owner != t->true_owner || !t->true_owner ||
        !registry_macro_detail((void *)(uintptr_t)t->object, CREATION_RNG_MACRO, &why) ||
        !registry_owner_detail((void *)(uintptr_t)t->object, "player", &why) ||
        !creation_read(t->object, 0x60, &r->macro, 8)) {
        r->error |= RC_IDENTITY;
    }
    r->controller = r->presence.first.controller;
    r->agent = r->presence.first.agent;
    r->slots = r->presence.first.slots;
    void *second = registry_creation_query(find, map, t->runtime, &fault);
    r->lookup_second = (uintptr_t)second;
    if (fault) {
        r->lookup = 5;
        r->error |= RC_LOOKUP;
        return;
    }
    if (r->lookup != 2 || second != first) {
        r->error |= RC_LOOKUP;
        if (second != first) {
            r->lookup = 3;
        }
    }
    registry_origin_identity again;
    registry_origin_identity_capture(&again, (void *)(uintptr_t)t->object, t->runtime);
    if (memcmp(&again, &r->presence, sizeof(again))) {
        r->error |= RC_LIFETIME;
    }
    if (!read_local(X4P(X4_RVA_UNIVERSE_ID_MAP), &r->map_after, 8) || r->map_after != r->map_before) {
        r->error |= RC_LOOKUP;
    }
    if (r->edge == 3) {
        r->relationship = r->presence.first.controller_state == PRESENCE_PRESENT &&
                          r->presence.first.agent_state == PRESENCE_PRESENT &&
                          r->controller == t->controller && r->agent == t->agent &&
                          r->slots == t->agent + 0xad0;
        if (!r->relationship) {
            r->error |= RC_IDENTITY;
        }
    }
}

static void registry_creation_trace_using(unsigned index, unsigned edge, snapshot_find_fn find, void *map) {
    if (!InterlockedCompareExchange(&registry_creation_configured, 0, 0) || !index) {
        return;
    }
    if (edge == 2) {
        DWORD last = GetLastError();
        AcquireSRWLockExclusive(&registry_creation_lock);
        for (unsigned i = 0; i < registry_creation_identity_count; i++) {
            if (registry_creation_identities[i].creation == index &&
                !registry_creation_identities[i].closed) {
                registry_creation_identities[i].error |= RC_UNWIND;
                registry_creation_identities[i].closed = 1;
                if (registry_creation_identity_open) {
                    --registry_creation_identity_open;
                }
            }
        }
        registry_creation_error_locked(RC_UNWIND);
        ReleaseSRWLockExclusive(&registry_creation_lock);
        SetLastError(last);
        return;
    }
    DWORD last = GetLastError();
    creation_record c;
    creation_token t;
    int exists = 0, parent_valid = 0;
    AcquireSRWLockShared(&creation_lock);
    if (index <= creation_count) {
        c = creation_records[index - 1];
        t = creation_selected;
        exists = 1;
        if (c.parent && c.parent <= creation_count) {
            const creation_record *p = &creation_records[c.parent - 1];
            if (p->kind == CREATION_INITIALIZE && p->parent && p->parent <= creation_count) {
                const creation_record *g = &creation_records[p->parent - 1];
                parent_valid = g->kind == CREATION_GENERATE && !g->parent && p->handle == c.handle &&
                               g->handle == c.handle && !p->complete && !g->complete;
            }
        }
    }
    ReleaseSRWLockShared(&creation_lock);
    if (!exists) {
        SetLastError(last);
        return;
    }
    uint64_t pending_order = 0;
    unsigned pending_kind = 0;
    if (c.kind == CREATION_PILOT && edge == 0 && t.runtime) {
        AcquireSRWLockShared(&registry_lock);
        for (unsigned i = 0; i < registry_pending_count; i++) {
            if (registry_pending[i].runtime == t.runtime) {
                pending_order = registry_pending[i].order;
                pending_kind = registry_pending[i].kind;
                break;
            }
        }
        ReleaseSRWLockShared(&registry_lock);
    }
    AcquireSRWLockExclusive(&registry_creation_lock);
    if (registry_creation_closing || !stats.active) {
        ReleaseSRWLockExclusive(&registry_creation_lock);
        SetLastError(last);
        return;
    }
    if (!registry_creation_handle && c.kind == CREATION_GENERATE && edge == 0 && !c.error && !c.parent &&
        t.handle == 0x500000003ULL) {
        registry_creation_handle = t.handle;
        registry_creation_tick = t.execution_tick;
        registry_creation_thread = t.thread;
    }
    if (!registry_creation_handle || c.handle != registry_creation_handle) {
        ReleaseSRWLockExclusive(&registry_creation_lock);
        SetLastError(last);
        return;
    }
    if (t.object) {
        if (registry_creation_object &&
            (registry_creation_object != t.object || registry_creation_runtime != t.runtime)) {
            registry_creation_error_locked(RC_LIFETIME);
        } else {
            registry_creation_object = t.object;
            registry_creation_runtime = t.runtime;
        }
    }
    if (t.true_owner) {
        if (registry_creation_owner && registry_creation_owner != t.true_owner) {
            registry_creation_error_locked(RC_LIFETIME);
        } else {
            registry_creation_owner = t.true_owner;
        }
    }
    int selected = c.subject == 1 && !c.foreign;
    unsigned stage = c.kind == CREATION_PILOT && selected                                 ? (edge ? 1 : 0)
                     : c.kind == CREATION_GENERATE && edge == 1                           ? 2
                     : c.kind == CREATION_SETTER && selected && c.stage == 2 && edge == 1 ? 3
                                                                                          : 4;
    if (stage == 4) {
        ReleaseSRWLockExclusive(&registry_creation_lock);
        SetLastError(last);
        return;
    }
    registry_creation_identity_record r = {0};
    r.edge = stage;
    r.sequence = ++registry_creation_sequence;
    r.md_anchor = registry_creation_anchor();
    r.creation = index;
    r.creation_enter = c.enter;
    r.creation_leave = c.leave;
    r.tick = stats.issued;
    r.thread = GetCurrentThreadId();
    r.handle = t.handle;
    r.open_scopes = registry_creation_open;
    r.creation_error = c.error;
    r.pending_order = pending_order;
    r.pending_kind = pending_kind;
    if (stage != registry_creation_identity_count || stage >= REGISTRY_CREATION_IDENTITIES) {
        registry_creation_error_locked(RC_DUPLICATE);
        ++registry_creation_dropped;
        ReleaseSRWLockExclusive(&registry_creation_lock);
        SetLastError(last);
        return;
    }
    ++registry_creation_identity_count;
    if (c.error || t.execution_tick != stats.issued || t.thread != r.thread ||
        t.handle != registry_creation_handle) {
        r.error |= RC_SCOPE;
    }
    if (stage == 0 && (c.kind != CREATION_PILOT || c.caller != 0xc8224f || !parent_valid || pending_kind ||
                       registry_creation_operation_count)) {
        r.error |= RC_SCOPE;
    }
    r.object = t.object;
    r.runtime = t.runtime;
    r.owner = t.true_owner;
    registry_creation_identities[stage] = r;
    ++registry_creation_identity_open;
    ReleaseSRWLockExclusive(&registry_creation_lock);
    registry_creation_identity_read(&r, &t, find, map);
    AcquireSRWLockShared(&creation_lock);
    int unchanged = index <= creation_count && !memcmp(&creation_records[index - 1], &c, sizeof(c)) &&
                    creation_selected.object == t.object && creation_selected.runtime == t.runtime &&
                    creation_selected.true_owner == t.true_owner && creation_selected.handle == t.handle &&
                    creation_selected.execution_tick == t.execution_tick;
    ReleaseSRWLockShared(&creation_lock);
    AcquireSRWLockExclusive(&registry_creation_lock);
    if (!unchanged) {
        r.error |= RC_LIFETIME;
    }
    if (registry_creation_closing || !stats.active) {
        r.error |= RC_STOP;
    }
    if (registry_creation_object != t.object || registry_creation_runtime != t.runtime ||
        registry_creation_owner != t.true_owner) {
        r.error |= RC_LIFETIME;
    }
    if (stage && (registry_creation_identities[0].object != r.object ||
                  registry_creation_identities[0].runtime != r.runtime ||
                  registry_creation_identities[0].owner != r.owner ||
                  registry_creation_identities[0].macro != r.macro)) {
        r.error |= RC_LIFETIME;
    }
    if (!r.error && !registry_creation_failures && stage <= 2) {
        r.admitted = 1;
        registry_creation_identity_admitted = 1;
    }
    r.complete = r.closed = 1;
    if (registry_creation_identity_open) {
        --registry_creation_identity_open;
    } else {
        r.error |= RC_SCOPE;
    }
    registry_creation_identities[stage] = r;
    registry_creation_error_locked(r.error);
    ReleaseSRWLockExclusive(&registry_creation_lock);
    SetLastError(last);
}
static void registry_creation_trace(unsigned index, unsigned edge) {
    if (!InterlockedCompareExchange(&registry_creation_configured, 0, 0)) {
        return;
    }
    if (edge == 2) {
        registry_creation_trace_using(index, edge, NULL, NULL);
        return;
    }
    DWORD last = GetLastError();
    void *map = NULL;
    if (!hash_ok(X4P(X4_RVA_UNIVERSE_ID_MAP_FIND), 184,
                 "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36") ||
        !read_local(X4P(X4_RVA_UNIVERSE_ID_MAP), &map, 8)) {
        map = NULL;
    }
    registry_creation_trace_using(index, edge, (snapshot_find_fn)(X4P(X4_RVA_UNIVERSE_ID_MAP_FIND)), map);
    SetLastError(last);
}
