/* Creation trace, part: enter, leave and abort of one record. */

/* ---- Enter, leave and abort of one record ---- */

/* A hooked call's record, when it falls inside the selected construction's window. */
static unsigned creation_enter_context(unsigned kind, uintptr_t caller, const uint64_t *args, unsigned count,
                                       void *tls) {
    if (!InterlockedCompareExchange(&creation_window, 0, 0) ||
        !InterlockedCompareExchange(&creation_enabled, 0, 0)) {
        return 0;
    }
    creation_record record = {0};
    creation_token token;
    unsigned index = 0;
    AcquireSRWLockExclusive(&creation_lock);
    if (!creation_enabled || creation_closing || !stats.active || boot_phase != 3 ||
        creation_selected.state < 1 || creation_selected.state > 4) {
        goto ignored;
    }
    /* Only the reserved UI window is observed; another thread naming the candidate is unsupported. */
    if (GetCurrentThreadId() != creation_selected.thread) {
        if (!creation_selected.object ||
            !((kind == CREATION_NAVIGATION || kind == CREATION_AGENT)
                      ? args[1] == creation_selected.object
                      : kind == CREATION_SETTER && args[0] == creation_selected.object)) {
            goto ignored;
        }
        record.foreign = 1;
        record.error |= CREATION_E_THREAD;
    }
    if (!creation_current && !record.foreign && kind != CREATION_GENERATE && kind != CREATION_NAVIGATION &&
        kind != CREATION_SETTER && kind != CREATION_BUILDER) {
        goto ignored;
    }
    if (!creation_current && kind == CREATION_NAVIGATION && args[1] != creation_selected.object) {
        goto ignored;
    }
    if (!creation_current && kind == CREATION_SETTER && args[0] != creation_selected.object) {
        goto ignored;
    }
    if (count > 10 || !kind || (kind > CREATION_RANGE && kind != CREATION_BUILDER)) {
        creation_error_locked(CREATION_E_SCOPE);
        goto ignored;
    }
    if (creation_count == CREATION_CAPACITY) {
        ++creation_dropped;
        creation_error_locked(CREATION_E_OVERFLOW);
        goto ignored;
    }
    record.kind = kind;
    record.count = count;
    record.parent = creation_current;
    record.stage = creation_selected.state < 4 ? 1 : 2;
    record.subject = 1;
    if (stats.issued != creation_selected.execution_tick) {
        record.error |= CREATION_E_TOKEN;
    }
    if (kind == CREATION_SETTER && !record.foreign) {
        if (!creation_selected.object) {
            record.subject = 3;
            ++creation_selected.unresolved_count;
        } else if (args[0] != creation_selected.object) {
            record.subject = 2;
            ++creation_selected.excluded_count;
        }
        if (!args[0]) {
            record.error |= CREATION_E_IDENTITY;
        }
    }
    if ((record.stage == 1 &&
         (kind == CREATION_NAVIGATION || kind == CREATION_AGENT || kind == CREATION_EVENT_QUERY ||
          kind == CREATION_POST || kind == CREATION_BUILDER)) ||
        (record.stage == 2 &&
         (kind == CREATION_GENERATE || kind == CREATION_INITIALIZE || kind == CREATION_PILOT))) {
        record.error |= CREATION_E_SCOPE;
    }
    record.depth = creation_current ? creation_records[creation_current - 1].depth + 1 : 1;
    if (record.depth > CREATION_DEPTH) {
        ++creation_dropped;
        creation_error_locked(CREATION_E_OVERFLOW);
        goto ignored;
    }
    record.caller = registry_local_rva((void *)caller);
    memcpy(record.args, args, count * 8);
    if (kind <= CREATION_HOOK_COUNT && kind != CREATION_RANDOM && kind != CREATION_SETTER &&
        record.caller != creation_patch_contracts[kind - 1].expected_caller) {
        record.error |= CREATION_E_CALLER;
    }
    if (kind == CREATION_SETTER && !creation_ancillary_caller(kind, record.caller)) {
        record.error |= CREATION_E_CALLER;
    }
    if (kind == CREATION_SETTER && record.subject == 1 && record.caller != 0x6cd8be) {
        record.error |= CREATION_E_CALLER;
    }
    if (kind == CREATION_RANDOM && record.caller != 0xe85531 && record.caller != 0xea90e1) {
        record.subject = 4;
        ++creation_selected.ancillary_rng;
        if (record.stage != 1 || !creation_ancillary_caller(kind, record.caller)) {
            record.error |= CREATION_E_CALLER;
        }
        unsigned parent_kind = creation_current ? creation_records[creation_current - 1].kind : 0;
        if (parent_kind != ((record.caller == 0x6bd8fd || record.caller == 0x14ddd3a)
                                    ? CREATION_PILOT
                                    : CREATION_INITIALIZE)) {
            record.error |= CREATION_E_SCOPE;
        }
    }
    if (kind == CREATION_RANDOM &&
        (!creation_current ||
         (record.caller == 0xe85531 && creation_records[creation_current - 1].kind != CREATION_AGENT) ||
         (record.caller == 0xea90e1 && creation_records[creation_current - 1].kind != CREATION_NAVIGATION))) {
        record.error |= CREATION_E_SCOPE;
    }
    if (!record.foreign && kind == CREATION_GENERATE) {
        if (creation_selected.state != 1 || creation_selected.generate_count || args[3]) {
            record.error |= CREATION_E_TOKEN;
        }
        if (creation_selected.state == 1) {
            creation_selected.state = 2;
        }
        ++creation_selected.generate_count;
    } else if (creation_selected.state < 2) {
        record.error |= CREATION_E_TOKEN;
    }
    if (!record.foreign && record.subject == 1) {
        if (kind == CREATION_INITIALIZE) {
            ++creation_selected.initialize_count;
        }
        if (kind == CREATION_PILOT) {
            ++creation_selected.pilot_count;
        }
        if (kind == CREATION_NAVIGATION) {
            ++creation_selected.navigation_count;
        }
        if (kind == CREATION_AGENT) {
            ++creation_selected.agent_count;
        }
        if (kind == CREATION_SETTER && record.stage == 2) {
            ++creation_selected.setter_count;
        }
        record.error |= creation_entry_identity(kind, args, &creation_selected);
    }
    token = creation_selected;
    record.handle = token.handle;
    record.phase_order = token.phase_order;
    record.enter = registry_md_next_order();
    index = ++creation_count;
    creation_current = index;
    creation_records[index - 1] = record;
    ++creation_open;
    if (creation_open > creation_peak) {
        creation_peak = creation_open;
    }
ignored:
    ReleaseSRWLockExclusive(&creation_lock);
    if (!index) {
        return 0;
    }
    record.error |= creation_snapshot_read(&record.before, &token, tls);
    if (kind == CREATION_RANDOM && record.subject == 1 && args[0] != record.before.rng_pointer) {
        record.error |= CREATION_E_IDENTITY;
    }
    if (kind == CREATION_RANDOM && record.subject == 4 && args[0] != record.before.rng_pointer &&
        record.caller != 0x14ddd3a) {
        record.error |= CREATION_E_IDENTITY;
    }
    record.error |= creation_aux_read(&record, 0);
    if (!creation_hooks_owned()) {
        record.error |= CREATION_E_OWNERSHIP;
    }
    AcquireSRWLockExclusive(&creation_lock);
    creation_records[index - 1].before = record.before;
    creation_records[index - 1].error |= record.error;
    creation_records[index - 1].aux_reads = record.aux_reads;
    creation_records[index - 1].proposed_type = record.proposed_type;
    creation_records[index - 1].published_before = record.published_before;
    creation_records[index - 1].rng_before = record.rng_before;
    creation_error_locked(record.error);
    ReleaseSRWLockExclusive(&creation_lock);
    return index;
}
static void creation_leave_context(unsigned index, uint64_t result, unsigned result_kind, void *tls) {
    if (!index) {
        return;
    }
    creation_record record;
    creation_token token;
    unsigned error = 0;
    AcquireSRWLockExclusive(&creation_lock);
    if (index > creation_count || creation_records[index - 1].complete) {
        creation_error_locked(CREATION_E_SCOPE);
        ReleaseSRWLockExclusive(&creation_lock);
        return;
    }
    record = creation_records[index - 1];
    if (creation_current != index) {
        error |= CREATION_E_SCOPE;
    }
    if (!record.foreign && record.kind == CREATION_GENERATE) {
        uint64_t object = 0, runtime = 0;
        error |= creation_ref_object(record.args[1], &object, &runtime);
        if (result != record.args[1] || object != creation_selected.object ||
            runtime != creation_selected.runtime) {
            error |= CREATION_E_RETURN;
        }
        if (record.stage == 1 && creation_selected.state == 2) {
            creation_selected.state = 3;
        } else {
            error |= CREATION_E_TOKEN;
        }
    } else if (!record.foreign && record.kind == CREATION_AGENT) {
        if (result != record.args[0] || !result || creation_selected.agent) {
            error |= CREATION_E_RETURN;
        } else {
            creation_selected.agent = result;
        }
    }
    token = creation_selected;
    ReleaseSRWLockExclusive(&creation_lock);
    error |= creation_snapshot_read(&record.after, &token, tls);
    error |= creation_aux_read(&record, 1);
    if (token.true_owner && record.after.identity.first.owner != token.true_owner) {
        error |= CREATION_E_IDENTITY;
    }
    if (record.kind == CREATION_NAVIGATION &&
        ((record.after.direct_reads & 127) != 127 || record.after.controller_owner != token.object ||
         record.after.controller_agent != token.agent || record.after.slots != token.agent + 0xad0)) {
        error |= CREATION_E_IDENTITY;
    }
    if (record.kind == CREATION_SETTER && record.subject == 1 && record.stage == 1 &&
        (record.proposed_type != 0x2a34b38 || record.published_before ||
         record.published_after != record.args[1] ||
         record.after.identity.first.controller != record.args[1] ||
         !creation_type(record.args[1], 0x2a34b38))) {
        error |= CREATION_E_IDENTITY;
    }
    if (record.kind == CREATION_SETTER && record.subject == 1 && record.stage == 2 &&
        (record.published_before != token.prior_static || record.published_after != token.controller ||
         record.after.identity.first.controller != token.controller ||
         record.after.controller_owner != token.object || record.after.controller_agent != token.agent ||
         record.after.slots != token.agent + 0xad0 || record.after.agent_owner != token.object)) {
        error |= CREATION_E_IDENTITY;
    }
    if (record.kind == CREATION_BUILDER &&
        (creation_selected_identity(&token) || record.after.identity.first.controller != token.controller ||
         !token.controller || !token.agent || record.after.controller_owner != token.object ||
         record.after.controller_agent != token.agent || record.after.slots != token.agent + 0xad0 ||
         record.after.agent_owner != token.object)) {
        error |= CREATION_E_IDENTITY;
    }
    AcquireSRWLockExclusive(&creation_lock);
    creation_record *stored = &creation_records[index - 1];
    stored->after = record.after;
    stored->result = result;
    stored->result_kind = result_kind;
    stored->aux_reads = record.aux_reads;
    stored->published_after = record.published_after;
    stored->rng_after = record.rng_after;
    if (record.kind == CREATION_SETTER && record.subject == 1 && record.stage == 1 && !record.foreign) {
        ++creation_selected.static_count;
        if (!stored->error && !error) {
            creation_selected.prior_static = record.args[1];
        }
    }
    stored->error |= error;
    stored->leave = registry_md_next_order();
    stored->complete = 1;
    if (creation_open) {
        --creation_open;
    } else {
        error |= CREATION_E_SCOPE;
        stored->error |= CREATION_E_SCOPE;
    }
    creation_current = record.parent;
    creation_error_locked(error);
    if (record.kind == CREATION_BUILDER) {
        creation_selected.callback_order = stored->leave;
        creation_selected.callback_tick = stats.issued;
        creation_selected.b_closed = 1;
        creation_selected.state = 5;
        InterlockedExchange(&creation_window, 0);
        if (creation_closing || !stats.active || creation_open ||
            stats.issued != creation_selected.execution_tick || creation_selected.navigation_count != 1 ||
            creation_selected.agent_count != 1 || creation_selected.setter_count != 1) {
            creation_error_locked(CREATION_E_SCOPE);
        }
    }
    ReleaseSRWLockExclusive(&creation_lock);
    registry_creation_trace(index, 1);
}
typedef void *(*creation_tls_reader)(void);
static unsigned creation_enter_with_tls_reader(unsigned kind, uintptr_t caller, const uint64_t *args,
                                               unsigned count, creation_tls_reader read_tls) {
    if (!InterlockedCompareExchange(&creation_window, 0, 0) ||
        !InterlockedCompareExchange(&creation_enabled, 0, 0) || !stats.active || boot_phase != 3) {
        return 0;
    }
    return creation_enter_context(kind, caller, args, count, read_tls());
}
static void creation_leave_with_tls_reader(unsigned index, uint64_t result, unsigned result_kind,
                                           creation_tls_reader read_tls) {
    if (!index) {
        return;
    }
    creation_leave_context(index, result, result_kind, read_tls());
}
static unsigned creation_enter(unsigned kind, uintptr_t caller, const uint64_t *args, unsigned count) {
    return creation_enter_with_tls_reader(kind, caller, args, count, registry_origin_tls);
}
static void creation_leave(unsigned index, uint64_t result, unsigned result_kind) {
    creation_leave_with_tls_reader(index, result, result_kind, registry_origin_tls);
}

/* From the live wrapper's finally only: a fault reads no arguments, TLS or out-references, whose lifetime may
 * have ended. The record stays unwound and incomplete. */
static void creation_abort(unsigned index) {
    if (!index) {
        return;
    }
    AcquireSRWLockExclusive(&creation_lock);
    InterlockedExchange(&creation_window, 0);
    if (index > creation_count) {
        creation_error_locked(CREATION_E_SCOPE | CREATION_E_UNWIND);
    } else {
        creation_record *r = &creation_records[index - 1];
        unsigned error = CREATION_E_UNWIND;
        if (!r->unwound && !r->complete) {
            if (creation_current != index) {
                error |= CREATION_E_SCOPE;
            }
            if (creation_open) {
                --creation_open;
            } else {
                error |= CREATION_E_SCOPE;
            }
            creation_current = r->parent;
            r->unwound = 1;
        }
        r->error |= error;
        creation_error_locked(error);
    }
    ReleaseSRWLockExclusive(&creation_lock);
    registry_creation_trace(index, 2);
}
