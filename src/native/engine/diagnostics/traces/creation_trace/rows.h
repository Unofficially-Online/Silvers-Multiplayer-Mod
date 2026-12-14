/* Creation trace, part: the status row and the 18 parts of a record. */

/* ---- Status and rows ---- */

/* Local diagnostic only: addresses and bank order are never portable. Eighteen parts per record; an
 * unfinished record is readable only after the trace closes, and invalid. */
#define CREATION_PARTS 18u
static int creation_status(char *out, size_t capacity) {
    AcquireSRWLockShared(&creation_lock);
    creation_token t = creation_selected;
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "2");
    status_int(&row, "started", creation_started);
    status_int(&row, "enabled", creation_enabled);
    status_int(&row, "closing", creation_closing);
    status_uint(&row, "count", creation_count);
    status_uint(&row, "parts", CREATION_PARTS);
    status_u64(&row, "failures", creation_failures);
    status_hex(&row, "first_error", creation_first_error);
    status_u64(&row, "dropped", creation_dropped);
    status_u64(&row, "open", creation_open);
    status_u64(&row, "peak", creation_peak);
    status_u64(&row, "restore_open", creation_restore_open);
    status_u64(&row, "restore_failures", creation_restore_failures);
    status_hex(&row, "owned", creation_owned);
    status_hex64(&row, "handle", t.handle);
    status_uint(&row, "state", t.state);
    status_u64(&row, "phase1", t.phase_order);
    status_u64(&row, "phase2", t.phase2_order);
    status_u64(&row, "builder_order", t.builder_order);
    status_hex64(&row, "builder_runtime", t.builder_runtime);
    status_uint(&row, "thread", t.thread);
    status_hex64(&row, "object", t.object);
    status_hex64(&row, "runtime", t.runtime);
    status_hex64(&row, "controller", t.controller);
    status_hex64(&row, "agent", t.agent);
    status_uint(&row, "generate", t.generate_count);
    status_uint(&row, "initialize", t.initialize_count);
    status_uint(&row, "pilot", t.pilot_count);
    status_uint(&row, "navigation", t.navigation_count);
    status_uint(&row, "agent_calls", t.agent_count);
    status_uint(&row, "setter", t.setter_count);
    status_text(&row, "sector_pose_supported", "0");
    status_text(&row, "enrollment_supported", "0");
    status_u64(&row, "reserved_tick", t.reserved_tick);
    status_u64(&row, "execution_tick", t.execution_tick);
    status_hex64(&row, "prior_static", t.prior_static);
    status_u64(&row, "callback_order", t.callback_order);
    status_u64(&row, "callback_tick", t.callback_tick);
    status_uint(&row, "a_closed", t.a_closed);
    status_uint(&row, "b_closed", t.b_closed);
    status_hex(&row, "a_error", t.a_error);
    status_hex(&row, "b_error", t.b_error);
    status_uint(&row, "static_calls", t.static_count);
    status_uint(&row, "excluded_setters", t.excluded_count);
    status_uint(&row, "unresolved_setters", t.unresolved_count);
    status_uint(&row, "ancillary_rng", t.ancillary_rng);
    status_uint(&row, "foreign_callbacks", t.foreign_callbacks);
    status_text(&row, "whole_rng_supported", "0");
    status_hex64(&row, "true_owner", t.true_owner);
    ReleaseSRWLockShared(&creation_lock);
    return status_end(&row);
}
/* Part 0: the call. */
static void creation_row_call(status_row *row, const creation_record *r) {
    status_uint(row, "kind", r->kind);
    status_u64(row, "enter", r->enter);
    status_u64(row, "leave", r->leave);
    status_hex64(row, "handle", r->handle);
    status_u64(row, "phase1", r->phase_order);
    status_uint(row, "parent", r->parent);
    status_uint(row, "depth", r->depth);
    status_hex_u64(row, "caller", r->caller);
    status_uint(row, "argc", r->count);
    status_hex64(row, "result", r->result);
    status_uint(row, "result_kind", r->result_kind);
    status_hex(row, "error", r->error);
    status_uint(row, "foreign", r->foreign);
}
/* Part 1: the call's ten argument words. */
static void creation_row_args(status_row *row, const creation_record *r) {
    status_key(row, "args");
    for (unsigned i = 0; i < sizeof(r->args) / sizeof(r->args[0]); i++) {
        status_append_text(row, i ? "," : "");
        status_append_hex64(row, r->args[i]);
    }
}
/* Parts 2 and 3: the snapshot before and after the call. */
static void creation_row_snapshot(status_row *row, const creation_snapshot *s) {
    status_uint(row, "thread", s->thread);
    status_uint(row, "ui", s->ui);
    status_uint(row, "main", s->main);
    status_hex64(row, "tls", s->tls);
    status_uint(row, "view", s->view);
    status_hex64(row, "time", s->time);
    status_hex64(row, "rng_pointer", s->rng_pointer);
    status_hex64(row, "rng", s->rng);
    status_uint(row, "read", s->read);
    status_uint(row, "write", s->write);
    status_hex(row, "reads", s->reads);
    status_uint(row, "stable", s->stable);
    status_hex64(row, "object", s->object);
    status_hex64(row, "runtime", s->runtime);
    status_hex64(row, "controller", s->controller);
    status_hex64(row, "controller_type", s->controller_type);
    status_hex64(row, "controller_owner", s->controller_owner);
    status_hex64(row, "slots", s->slots);
    status_hex64(row, "controller_agent", s->controller_agent);
    status_hex64(row, "agent", s->agent);
    status_hex64(row, "agent_owner", s->agent_owner);
    status_hex64(row, "timer", s->timer);
    status_hex64(row, "c0", s->cache_time);
    status_hex_u64_digits(row, "c8", s->cache_index, 8);
    status_hex64(row, "d0", s->other_time);
    status_hex(row, "direct_reads", s->direct_reads);
    status_uint(row, "identity_recorded", s->identity.recorded);
    status_uint(row, "identity_stable", s->identity.stable);
}
/* Parts 4 to 7: one identity sample of a snapshot. */
static void creation_row_sample(status_row *row, const registry_presence_sample *a) {
    status_hex64(row, "object", a->object);
    status_hex_u64(row, "type", a->type);
    status_hex64(row, "actual", a->actual);
    status_uint(row, "object_state", a->object_state);
    status_hex_u64(row, "owner_getter", a->owner_getter);
    status_hex64(row, "owner", a->owner);
    status_uint(row, "owner_state", a->owner_state);
    status_hex64(row, "controller", a->controller);
    status_hex_u64(row, "controller_type", a->controller_type);
    status_hex64(row, "controller_owner", a->controller_owner);
    status_uint(row, "controller_state", a->controller_state);
    status_hex64(row, "slots", a->slots);
    status_hex64(row, "agent", a->agent);
    status_hex64(row, "agent_owner", a->agent_owner);
    status_uint(row, "agent_state", a->agent_state);
    status_hex(row, "reads", a->reads);
    status_hex64(row, "raw_type", a->raw_type);
    status_hex64(row, "raw_owner_getter", a->raw_owner_getter);
    status_hex64(row, "raw_controller_type", a->raw_controller_type);
}
/* Parts 8 to 15: one navigation or parameters block of a snapshot (pieces 0 to 3, each as large) as
 * hexadecimal, raw=<hex>; 0 when it does not fit whole. */
static int creation_row_raw(status_row *row, const creation_snapshot *s, unsigned piece) {
    static const char digits[] = "0123456789abcdef";
    const unsigned char *raw = piece < 2 ? s->navigation[piece] : s->parameters[piece - 2];
    char hex[2 * sizeof(s->navigation[0]) + 1];
    if (!status_has_room(row, sizeof("raw=") - 1 + 2 * sizeof(s->navigation[0]))) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(s->navigation[0]); i++) {
        hex[2 * i] = digits[raw[i] >> 4];
        hex[2 * i + 1] = digits[raw[i] & 15];
    }
    hex[2 * sizeof(s->navigation[0])] = 0;
    status_text(row, "raw", hex);
    return 1;
}
/* Part 16: the script range. */
static void creation_row_range(status_row *row, const creation_record *r) {
    status_hex_u64(row, "verified", r->range_verified);
    status_uint(row, "source", r->range_source);
    status_hex_u64(row, "pc", r->range_pc);
    status_hex_u64(row, "context_pc", r->range_context_pc);
    status_hex64(row, "entity", r->range_entity);
    status_uint(row, "depth", r->range_depth);
    status_hex(row, "reads", r->range_reads);
    status_hex64(row, "script_hash", r->range_script_hash);
    status_text(row, "script", r->range_script[0] ? r->range_script : "none");
}
/* Part 17: the publication. */
static void creation_row_publication(status_row *row, const creation_record *r) {
    status_uint(row, "stage", r->stage);
    status_uint(row, "subject", r->subject);
    status_hex_u64(row, "proposed_type", r->proposed_type);
    status_hex64(row, "published_before", r->published_before);
    status_hex64(row, "published_after", r->published_after);
    status_hex64(row, "rng_before", r->rng_before);
    status_hex64(row, "rng_after", r->rng_after);
    status_hex(row, "reads", r->aux_reads);
}
static int creation_row(unsigned index, unsigned part, char *out, size_t capacity) {
    if (part >= CREATION_PARTS) {
        return 0;
    }
    creation_record r;
    AcquireSRWLockShared(&creation_lock);
    int exists = index < creation_count && (creation_records[index].complete || creation_closing);
    if (exists) {
        r = creation_records[index];
    }
    ReleaseSRWLockShared(&creation_lock);
    if (!exists) {
        return 0;
    }
    status_row head = status_begin(out, capacity);
    status_text(&head, "schema", "2");
    status_uint(&head, "index", index + 1);
    status_uint(&head, "part", part);
    status_uint(&head, "complete", r.complete);
    status_append_text(&head, " "); /* the part's own row follows */
    const int n = status_end(&head);
    if (!n) {
        return 0;
    }
    status_row row = status_begin(out + n, capacity - (size_t)n);
    if (part == 0) {
        creation_row_call(&row, &r);
    } else if (part == 1) {
        creation_row_args(&row, &r);
    } else if (part == 2 || part == 3) {
        creation_row_snapshot(&row, part == 2 ? &r.before : &r.after);
    } else if (part >= 4 && part <= 7) {
        const creation_snapshot *s = part < 6 ? &r.before : &r.after;
        creation_row_sample(&row, (part & 1) ? &s->identity.second : &s->identity.first);
    } else if (part >= 8 && part <= 15) {
        const creation_snapshot *s = part < 12 ? &r.before : &r.after;
        if (!creation_row_raw(&row, s, (part - 8) % 4)) {
            return 0;
        }
    } else if (part == 16) {
        creation_row_range(&row, &r);
    } else {
        creation_row_publication(&row, &r);
    }
    const int added = status_end(&row);
    return added ? n + added : 0;
}
