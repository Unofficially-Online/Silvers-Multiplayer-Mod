/* Registry creation, part: every registry observation of it, paired with its AI scope. */

/* ---- Operations ---- */

static void registry_creation_origin_enter(registry_origin_scope *scope) {
    if (InterlockedCompareExchange(&registry_creation_configured, 0, 0)) {
        scope->creation_owner_thread = GetCurrentThreadId();
    }
}
static int registry_creation_scope_matches(const registry_origin_scope *scope, void *object,
                                           uint64_t runtime) {
    if (!scope || !scope->admitted || scope->closed || scope->creation_owner_thread != GetCurrentThreadId() ||
        !scope->context) {
        return 0;
    }
    void *entity = NULL;
    uint64_t actual = 0;
    if (!read_local(object ? (unsigned char *)object + 8 : NULL, &actual, 8) || actual != runtime ||
        !read_local((unsigned char *)scope->context + X4_OFF_AI_SCRIPT_CONTEXT_ENTITY, &entity, 8)) {
        return 0;
    }
    for (unsigned depth = 0; entity && depth < 16; depth++) {
        if (entity == object) {
            return 1;
        }
        void *next = NULL;
        if (!x4_component_read_parent_at((unsigned char *)entity, &next, 8) || next == entity) {
            return 0;
        }
        entity = next;
    }
    return 0;
}
static void registry_creation_observe(void *object, uint64_t runtime, unsigned kind) {
    if (!InterlockedCompareExchange(&registry_creation_configured, 0, 0)) {
        return;
    }
    DWORD last = GetLastError();
    registry_origin_scope *scope = registry_origin_current;
    registry_creation_operation r = {0};
    r.object = (uintptr_t)object;
    r.runtime = runtime;
    r.kind = kind;
    r.thread = GetCurrentThreadId();
    r.tick = stats.issued;
    AcquireSRWLockShared(&registry_creation_lock);
    int selected = !registry_creation_closing && stats.active && registry_creation_runtime &&
                   (runtime == registry_creation_runtime || r.object == registry_creation_object);
    ReleaseSRWLockShared(&registry_creation_lock);
    if (!selected) {
        SetLastError(last);
        return;
    }
    /* A read outside every lock, of the selected subject's scope only; admission is checked again below. */
    int scope_matches = kind == REGISTRY_AI && registry_creation_scope_matches(scope, object, runtime);
    AcquireSRWLockExclusive(&registry_creation_lock);
    if (registry_creation_closing || !stats.active || !registry_creation_runtime ||
        (runtime != registry_creation_runtime && r.object != registry_creation_object)) {
        goto done;
    }
    r.handle = registry_creation_handle;
    r.identity_at_entry = registry_creation_identity_admitted;
    r.enter = ++registry_creation_sequence;
    r.md_enter = registry_creation_anchor();
    if (registry_creation_operation_count == REGISTRY_CREATION_OPERATIONS) {
        ++registry_creation_dropped;
        registry_creation_error_locked(RC_OVERFLOW);
        goto done;
    }
    if (runtime != registry_creation_runtime || r.object != registry_creation_object) {
        r.error |= RC_LIFETIME;
    }
    if (r.thread != registry_creation_thread) {
        r.error |= RC_THREAD;
        ++registry_creation_workers;
    }
    if (r.tick != registry_creation_tick) {
        r.error |= RC_SCOPE;
    }
    if (kind < 1 || kind > 17) {
        r.error |= RC_UNSUPPORTED;
    } else {
        registry_creation_kinds |= 1u << (kind - 1);
    }
    /* Only an AI update inside one of the four hooked scopes has an exact return to pair with; an AI call
     * around a Params or Nav update cannot pair it. */
    if (kind == REGISTRY_AI && scope_matches && scope && scope->admitted && !scope->closed &&
        scope->creation_owner_thread == r.thread && scope->source >= 1 && scope->source <= 4 &&
        scope->creation_note_count < 16) {
        r.paired = 1;
        r.source = scope->source;
        r.caller = registry_local_rva((void *)scope->caller);
        r.context = (uintptr_t)scope->context;
        r.exec = (uintptr_t)scope->exec;
        r.program = (uintptr_t)scope->program;
        r.begin = scope->begin;
        r.end = scope->end;
        r.mode = scope->mode;
        r.creation = scope->creation_index;
        ++registry_creation_open;
        if (registry_creation_open > registry_creation_peak) {
            registry_creation_peak = registry_creation_open;
        }
        scope->creation_notes[scope->creation_note_count++] = registry_creation_operation_count + 1;
    } else {
        r.error |= RC_UNSUPPORTED;
        ++registry_creation_unpaired;
        if (kind == REGISTRY_AI && scope && !scope_matches) {
            r.error |= RC_SCOPE;
        }
        if (scope && scope->creation_note_count >= 16) {
            r.error |= RC_OVERFLOW;
        }
    }
    /* The metadata is read later, outside the lock; the row keeps any refusal and grants no actor lookup. */
    unsigned index = registry_creation_operation_count++;
    registry_creation_operations[index] = r;
    ReleaseSRWLockExclusive(&registry_creation_lock);
    if (object && !creation_read((uintptr_t)object, 0x348, &r.owner, 8)) {
        r.error |= RC_READ;
    }
    if (r.paired) {
        r.script_hash = scope->context ? ai_script(scope->context, r.script) : 0;
        if (scope->source == REGISTRY_ORIGIN_RANGE) {
            interrupt_origin origin = interrupt_origin_read(scope->caller);
            if (origin.source == 1) {
                r.verified = origin.caller;
            }
            if (r.verified == 0x1066dc6 && r.begin == 0 && r.end == 4 && r.mode == 1 &&
                !strcmp(r.script, "orders.base")) {
                r.classification = 1;
            }
        } else if (scope->source == REGISTRY_ORIGIN_AI && r.caller == 0x106e3fb && interrupt_origin_ready &&
                   interrupt_origin_owned()) {
            r.verified = r.caller;
            r.classification = 2;
        }
        if (!r.classification) {
            r.error |= RC_UNSUPPORTED;
        }
    }
    AcquireSRWLockExclusive(&registry_creation_lock);
    if (registry_creation_closing || !stats.active) {
        r.error |= RC_STOP;
        r.stop_overlap = 1;
    }
    if (registry_creation_owner && r.owner != registry_creation_owner) {
        r.error |= RC_LIFETIME;
    }
    r.captured = 1;
    registry_creation_operations[index] = r;
    registry_creation_error_locked(r.error);
done:
    ReleaseSRWLockExclusive(&registry_creation_lock);
    SetLastError(last);
}
static void registry_creation_origin_end(registry_origin_scope *scope, uint64_t result, int normal) {
    if (!scope->creation_note_count) {
        return;
    }
    DWORD last = GetLastError();
    AcquireSRWLockExclusive(&registry_creation_lock);
    for (unsigned n = 0; n < scope->creation_note_count; n++) {
        unsigned index = scope->creation_notes[n];
        if (!index || index > registry_creation_operation_count) {
            registry_creation_error_locked(RC_SCOPE);
            continue;
        }
        registry_creation_operation *r = &registry_creation_operations[index - 1];
        if (r->closed) {
            registry_creation_error_locked(RC_DUPLICATE);
            continue;
        }
        r->leave = ++registry_creation_sequence;
        r->md_leave = registry_creation_anchor();
        r->closed = 1;
        r->normal = normal != 0;
        r->unwound = !normal;
        if (normal) {
            r->result = result;
        } else {
            r->error |= RC_UNWIND;
        }
        if (registry_creation_closing) {
            r->stop_overlap = 1;
            r->error |= RC_STOP;
        }
        if (r->thread != GetCurrentThreadId()) {
            r->error |= RC_THREAD;
        }
        if (registry_creation_open) {
            --registry_creation_open;
        } else {
            r->error |= RC_SCOPE;
        }
        registry_creation_error_locked(r->error);
    }
    scope->creation_note_count = 0;
    ReleaseSRWLockExclusive(&registry_creation_lock);
    SetLastError(last);
}
static void registry_creation_stop(void) {
    AcquireSRWLockExclusive(&registry_creation_lock);
    registry_creation_closing = 1;
    /* Also closes a configuration between its check and this lock; no X4 state is touched. */
    if (!registry_creation_configured) {
        ReleaseSRWLockExclusive(&registry_creation_lock);
        return;
    }
    if (registry_creation_open > registry_creation_stop_open) {
        registry_creation_stop_open = registry_creation_open;
    }
    if (registry_creation_identity_open > registry_creation_identity_stop_open) {
        registry_creation_identity_stop_open = registry_creation_identity_open;
    }
    for (unsigned i = 0; i < registry_creation_operation_count; i++) {
        if (registry_creation_operations[i].paired && !registry_creation_operations[i].closed) {
            registry_creation_operations[i].stop_overlap = 1;
            registry_creation_operations[i].error |= RC_STOP;
        }
    }
    if (registry_creation_open || registry_creation_identity_open) {
        registry_creation_error_locked(RC_STOP);
    }
    ReleaseSRWLockExclusive(&registry_creation_lock);
}
