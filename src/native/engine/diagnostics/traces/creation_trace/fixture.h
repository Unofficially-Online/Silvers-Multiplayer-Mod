/* Creation trace, part: the MD reservation, the deferred bind, origin scopes. */

/* ---- The MD reservation, the deferred bind, origin scopes ---- */

/* The builder's deferred bind callback: a diagnostic boundary that closes the window, not a bind (the caller
 * binds next). A foreign or stale callback never closes it. A stop can win either step: both are failures. */
static void creation_bind_note_using(uint64_t handle, uint64_t runtime, creation_tls_reader read_tls) {
    if (!InterlockedCompareExchange(&creation_enabled, 0, 0)) {
        return;
    }
    AcquireSRWLockExclusive(&creation_lock);
    int eligible = creation_enabled && !creation_closing && stats.active && boot_phase == 3 &&
                   creation_selected.state == 4;
    if (eligible && (handle != creation_selected.handle || runtime != creation_selected.runtime)) {
        ++creation_selected.foreign_callbacks;
        eligible = 0;
    }
    if (eligible) {
        unsigned error = (GetCurrentThreadId() != creation_selected.thread ? CREATION_E_THREAD : 0) |
                         (stats.issued != creation_selected.execution_tick ? CREATION_E_TOKEN : 0) |
                         (creation_current ? CREATION_E_SCOPE : 0);
        if (error) {
            creation_error_locked(error);
            eligible = 0;
        }
    }
    ReleaseSRWLockExclusive(&creation_lock);
    if (!eligible) {
        return;
    }
    uint64_t args[] = {handle, runtime};
    DWORD saved = GetLastError();
    unsigned index = creation_enter_with_tls_reader(CREATION_BUILDER, 0, args, 2, read_tls);
    creation_leave_with_tls_reader(index, 0, 0, read_tls);
    SetLastError(saved);
}
static void creation_bind_note(uint64_t handle, uint64_t runtime) {
    creation_bind_note_using(handle, runtime, registry_origin_tls);
}
static int creation_bind_arguments(const char *handle_text, size_t handle_length, const char *runtime_text,
                                   size_t runtime_length, uint64_t *handle, uint64_t *runtime) {
    /* The registry's own parsers, once: a malformed callback has no identity and never becomes a deadline. */
    if (!registry_handle(handle_text, handle_length, handle) ||
        !registry_runtime_text(runtime_text, runtime_length, runtime)) {
        return 0;
    }
    creation_bind_note(*handle, *runtime);
    return 1;
}

/* MD runs the queued Setup action in the reservation's tick or the next: that event's tick is joined to the
 * one pending reservation, never written over the reservation tick. */
static int creation_reservation_tick(uint64_t handle, uint64_t event_tick, uint64_t *reserved_tick) {
    int valid = 0;
    unsigned pending = 0, actor = 0;
    dynamic_ship reservation = {0};
    AcquireSRWLockShared(&registry_lock);
    if (dynamic_ship_count <= ACTOR_DYNAMIC_COUNT) {
        for (unsigned i = 0; i < dynamic_ship_count; i++) {
            if (!dynamic_ships[i].bound_tick) {
                ++pending;
                if (dynamic_ships[i].handle == handle) {
                    reservation = dynamic_ships[i];
                    actor = i + ACTOR_DYNAMIC_FIRST;
                }
            }
        }
        valid = pending == 1 && actor && !registry_failures && !actor_components[actor - 1] &&
                !actor_ids[actor - 1];
    }
    ReleaseSRWLockShared(&registry_lock);
    if (!valid || handle != 0x0000000500000003ULL || reservation.reserved_tick != 5 ||
        reservation.reserved_tick != handle >> 32 || reservation.bound_tick || reservation.prepared_tick ||
        memcmp(reservation.macro, "ship_arg_xl_builder_01_a_macro",
               sizeof("ship_arg_xl_builder_01_a_macro")) ||
        memcmp(reservation.owner, "player", sizeof("player")) || event_tick < reservation.reserved_tick ||
        event_tick > reservation.reserved_tick + 1) {
        return 0;
    }
    *reserved_tick = reservation.reserved_tick;
    return 1;
}
static void creation_md_note(unsigned kind, unsigned phase, unsigned edge, uint64_t order,
                             uint64_t event_tick, uint64_t handle, uint64_t payload, unsigned pending,
                             unsigned error, unsigned thread, unsigned reads) {
    if (!InterlockedCompareExchange(&creation_enabled, 0, 0)) {
        return;
    }
    uint64_t reserved_tick = 0;
    int reservation_valid = 0;
    if (kind == 1 && phase == 1 && edge == 1) {
        reservation_valid = creation_reservation_tick(handle, event_tick, &reserved_tick);
    }
    AcquireSRWLockExclusive(&creation_lock);
    if (!creation_enabled || creation_closing || !stats.active || boot_phase != 3) {
        goto done;
    }
    if (kind == 1 && phase == 1 && edge == 1) {
        if (creation_selected.state || creation_failures || !reservation_valid || pending != 1 ||
            event_tick != stats.issued || thread != ui_thread || error || reads != 31) {
            InterlockedExchange(&creation_window, 0);
            creation_error_locked(CREATION_E_TOKEN);
            goto done;
        }
        creation_selected.handle = handle;
        creation_selected.phase_order = order;
        creation_selected.thread = thread;
        creation_selected.state = 1;
        creation_selected.reserved_tick = reserved_tick;
        creation_selected.execution_tick = event_tick;
        InterlockedExchange(&creation_window, 1);
    } else if (kind == 1 && phase == 2 && edge == 0) {
        creation_selected.phase2_order = order;
        if (event_tick != creation_selected.execution_tick || event_tick != stats.issued ||
            handle != creation_selected.handle || thread != creation_selected.thread || error ||
            reads != 31 || pending != 1 || creation_selected.state != 3 || creation_open ||
            creation_selected.generate_count != 1 || creation_selected.initialize_count != 1 ||
            creation_selected.pilot_count != 1 || creation_selected.navigation_count ||
            creation_selected.agent_count || creation_selected.setter_count ||
            creation_selected.static_count != 1 || !creation_selected.prior_static) {
            creation_error_locked(CREATION_E_SCOPE);
        }
        /* An unresolved admission is kept, not rewritten; it must prove another address once known. */
        for (unsigned i = 0; i < creation_count; i++) {
            if (creation_records[i].subject == 3 &&
                (!creation_records[i].args[0] || creation_records[i].args[0] == creation_selected.object)) {
                creation_error_locked(CREATION_E_IDENTITY);
            }
        }
        creation_selected.a_closed = 1;
        creation_selected.state = 4;
    } else if (kind == 2 && edge == 0) {
        creation_selected.builder_order = order;
        creation_selected.builder_runtime = payload;
        if (event_tick != creation_selected.execution_tick || event_tick != stats.issued ||
            creation_selected.state != 4 || !payload || payload != creation_selected.runtime ||
            handle != creation_selected.handle || thread != creation_selected.thread || error) {
            creation_error_locked(CREATION_E_IDENTITY);
        }
    }
done:
    ReleaseSRWLockExclusive(&creation_lock);
}
static unsigned creation_range_enter(const registry_origin_scope *scope) {
    if (!InterlockedCompareExchange(&creation_window, 0, 0) ||
        !InterlockedCompareExchange(&creation_enabled, 0, 0) || scope->source != REGISTRY_ORIGIN_RANGE ||
        !creation_current) {
        return 0;
    }
    DWORD saved_error = GetLastError();
    uint64_t args[] = {(uintptr_t)scope->exec,
                       (uintptr_t)scope->context,
                       (uintptr_t)scope->program,
                       scope->begin,
                       scope->end,
                       scope->mode};
    unsigned index = creation_enter(CREATION_RANGE, scope->caller, args, 6);
    if (index) {
        interrupt_origin origin = interrupt_origin_read(scope->caller);
        creation_record copy = {0};
        uint64_t object = 0;
        AcquireSRWLockShared(&creation_lock);
        object = creation_selected.object;
        ReleaseSRWLockShared(&creation_lock);
        copy.range_verified = origin.caller;
        copy.range_source = origin.source;
        if (scope->exec && creation_read((uintptr_t)scope->exec, 0x18, &copy.range_pc, 8)) {
            copy.range_reads |= 1;
        }
        if (scope->context && creation_read((uintptr_t)scope->context, 0x140, &copy.range_context_pc, 8)) {
            copy.range_reads |= 2;
        }
        uint64_t entity = 0;
        if (scope->context && creation_read((uintptr_t)scope->context, 0x120, &entity, 8) && entity &&
            creation_read(entity, 8, &copy.range_entity, 8) && copy.range_entity) {
            for (unsigned depth = 0; entity && depth < 16; depth++) {
                if (entity == object) {
                    copy.range_depth = depth;
                    copy.range_reads |= 4;
                    break;
                }
                uint64_t next = 0;
                if (!creation_read(entity, 0x70, &next, 8) || next == entity) {
                    break;
                }
                entity = next;
            }
        }
        copy.range_script_hash = scope->context ? ai_script(scope->context, copy.range_script) : 0;
        if (copy.range_script_hash) {
            copy.range_reads |= 8;
        } else {
            strcpy(copy.range_script, "unsupported");
        }
        unsigned error =
                (origin.source != 1 ? CREATION_E_CALLER : 0) | (copy.range_reads != 15 ? CREATION_E_READ : 0);
        AcquireSRWLockExclusive(&creation_lock);
        creation_record *r = &creation_records[index - 1];
        r->range_verified = copy.range_verified;
        r->range_source = copy.range_source;
        r->range_pc = copy.range_pc;
        r->range_context_pc = copy.range_context_pc;
        r->range_entity = copy.range_entity;
        r->range_depth = copy.range_depth;
        r->range_script_hash = copy.range_script_hash;
        r->range_reads = copy.range_reads;
        memcpy(r->range_script, copy.range_script, sizeof(r->range_script));
        r->error |= error;
        creation_error_locked(error);
        ReleaseSRWLockExclusive(&creation_lock);
    }
    SetLastError(saved_error);
    return index;
}
static void creation_range_leave(unsigned index, uint64_t result) {
    DWORD saved_error = GetLastError();
    creation_leave(index, result, 1);
    SetLastError(saved_error);
}
static void creation_range_abort(unsigned index) {
    DWORD saved_error = GetLastError();
    creation_abort(index);
    SetLastError(saved_error);
}
