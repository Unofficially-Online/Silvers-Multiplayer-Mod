/* Registry creation, part: the REGISTRY_CREATION_* rows. */

/* ---- Rows ---- */

static int registry_creation_status(char *out, size_t capacity) {
    AcquireSRWLockShared(&registry_creation_lock);
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "1");
    status_int(&row, "configured", registry_creation_configured);
    status_uint(&row, "closing", registry_creation_closing);
    status_u64(&row, "sequence", registry_creation_sequence);
    status_uint(&row, "identities", registry_creation_identity_count);
    status_uint(&row, "operations", registry_creation_operation_count);
    status_u64(&row, "failures", registry_creation_failures);
    status_u64(&row, "dropped", registry_creation_dropped);
    status_uint(&row, "open", registry_creation_open);
    status_uint(&row, "peak", registry_creation_peak);
    status_uint(&row, "stop_open", registry_creation_stop_open);
    status_uint(&row, "identity_open", registry_creation_identity_open);
    status_uint(&row, "identity_stop_open", registry_creation_identity_stop_open);
    status_uint(&row, "unpaired", registry_creation_unpaired);
    status_uint(&row, "workers", registry_creation_workers);
    status_hex(&row, "kinds", registry_creation_kinds);
    status_hex64(&row, "handle", registry_creation_handle);
    status_hex64(&row, "runtime", registry_creation_runtime);
    status_u64(&row, "tick", registry_creation_tick);
    status_uint(&row, "thread", registry_creation_thread);
    status_uint(&row, "identity_admitted", registry_creation_identity_admitted);
    status_text(&row, "publication", "0");
    status_text(&row, "ready", "0");
    status_text(&row, "preparation_supported", "0");
    status_text(&row, "worker_exclusion_supported", "0");
    status_text(&row, "lifetime_lease_supported", "0");
    ReleaseSRWLockShared(&registry_creation_lock);
    return status_end(&row);
}
/* Part 0: the creation's enter and leave, its object, owner, controller and agent, the lookups and the
 * presence counts. */
static void registry_creation_identity_part0(status_row *row, const registry_creation_identity_record *r) {
    status_u64(row, "creation_enter", r->creation_enter);
    status_u64(row, "creation_leave", r->creation_leave);
    status_u64(row, "tick", r->tick);
    status_uint(row, "thread", r->thread);
    status_hex64(row, "handle", r->handle);
    status_hex64(row, "object", r->object);
    status_hex64(row, "runtime", r->runtime);
    status_hex64(row, "owner", r->owner);
    status_hex64(row, "macro", r->macro);
    status_uint(row, "lookup", r->lookup);
    status_hex64(row, "lookup_first", r->lookup_first);
    status_hex64(row, "lookup_second", r->lookup_second);
    status_hex64(row, "map_before", r->map_before);
    status_hex64(row, "map_after", r->map_after);
    status_hex64(row, "controller", r->controller);
    status_hex64(row, "agent", r->agent);
    status_hex64(row, "slots", r->slots);
    status_uint(row, "admitted", r->admitted);
    status_uint(row, "relationship", r->relationship);
    status_uint(row, "open_scopes", r->open_scopes);
    status_hex(row, "creation_error", r->creation_error);
    status_uint(row, "presence_recorded", r->presence.recorded);
    status_uint(row, "presence_stable", r->presence.stable);
    status_u64(row, "pending_order", r->pending_order);
    status_uint(row, "pending_kind", r->pending_kind);
}
/* Parts 1 and 2: the first or the second presence sample. */
static void registry_creation_identity_presence(status_row *row, const registry_presence_sample *p) {
    status_hex64(row, "object", p->object);
    status_hex_u64(row, "type", p->type);
    status_hex64(row, "actual", p->actual);
    status_hex_u64(row, "owner_getter", p->owner_getter);
    status_hex64(row, "owner", p->owner);
    status_hex64(row, "controller", p->controller);
    status_hex_u64(row, "controller_type", p->controller_type);
    status_hex64(row, "controller_owner", p->controller_owner);
    status_hex64(row, "slots", p->slots);
    status_hex64(row, "agent", p->agent);
    status_hex64(row, "agent_owner", p->agent_owner);
    status_hex(row, "reads", p->reads);
    status_uint(row, "object_state", p->object_state);
    status_uint(row, "owner_state", p->owner_state);
    status_uint(row, "controller_state", p->controller_state);
    status_uint(row, "agent_state", p->agent_state);
}
static int registry_creation_identity_format(unsigned index, unsigned part, char *out, size_t capacity) {
    registry_creation_identity_record r;
    AcquireSRWLockShared(&registry_creation_lock);
    int exists = index >= 1 && index <= registry_creation_identity_count && part <= 2;
    if (exists) {
        r = registry_creation_identities[index - 1];
        exists = r.closed || registry_creation_closing;
    }
    ReleaseSRWLockShared(&registry_creation_lock);
    if (!exists) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "1");
    status_uint(&row, "index", index);
    status_uint(&row, "part", part);
    status_u64(&row, "sequence", r.sequence);
    status_u64(&row, "md_anchor", r.md_anchor);
    status_u64(&row, "creation", r.creation);
    status_uint(&row, "edge", r.edge);
    status_uint(&row, "complete", r.complete);
    status_uint(&row, "closed", r.closed);
    status_hex(&row, "error", r.error);
    if (!status_fits(&row)) {
        return 0;
    }
    if (!part) {
        registry_creation_identity_part0(&row, &r);
    } else {
        registry_creation_identity_presence(&row, part == 1 ? &r.presence.first : &r.presence.second);
    }
    return status_end(&row);
}
static int registry_creation_operation_format(unsigned index, char *out, size_t capacity) {
    registry_creation_operation r;
    AcquireSRWLockShared(&registry_creation_lock);
    int exists = index >= 1 && index <= registry_creation_operation_count;
    if (exists) {
        r = registry_creation_operations[index - 1];
        exists = (r.captured && (!r.paired || r.closed)) || registry_creation_closing;
    }
    ReleaseSRWLockShared(&registry_creation_lock);
    if (!exists) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "1");
    status_uint(&row, "index", index);
    status_u64(&row, "enter", r.enter);
    status_u64(&row, "leave", r.leave);
    status_u64(&row, "md_enter", r.md_enter);
    status_u64(&row, "md_leave", r.md_leave);
    status_u64(&row, "tick", r.tick);
    status_uint(&row, "thread", r.thread);
    status_hex64(&row, "handle", r.handle);
    status_hex64(&row, "object", r.object);
    status_hex64(&row, "runtime", r.runtime);
    status_hex64(&row, "owner", r.owner);
    status_uint(&row, "kind", r.kind);
    status_uint(&row, "source", r.source);
    status_hex_u64(&row, "caller", r.caller);
    status_hex_u64(&row, "verified", r.verified);
    status_hex64(&row, "context", r.context);
    status_hex64(&row, "exec", r.exec);
    status_hex64(&row, "program", r.program);
    status_hex_u64(&row, "begin", r.begin);
    status_hex_u64(&row, "end", r.end);
    status_uint(&row, "mode", r.mode);
    status_hex64(&row, "script_hash", r.script_hash);
    status_text(&row, "script", r.script[0] ? r.script : "none");
    status_u64(&row, "creation", r.creation);
    status_uint(&row, "classification", r.classification);
    status_uint(&row, "paired", r.paired);
    status_uint(&row, "captured", r.captured);
    status_uint(&row, "closed", r.closed);
    status_uint(&row, "normal", r.normal);
    status_uint(&row, "unwound", r.unwound);
    status_uint(&row, "stop_overlap", r.stop_overlap);
    status_hex(&row, "error", r.error);
    status_uint(&row, "identity_at_entry", r.identity_at_entry);
    status_hex64(&row, "result", r.result);
    return status_end(&row);
}
