/* Creation trace, part: the status row and the 18 parts of a record. */

/* ---- Status and rows ---- */

/* Local diagnostic only: addresses and bank order are never portable. Eighteen parts per record; an
 * unfinished record is readable only after the trace closes, and invalid. */
#define CREATION_PARTS 18u
static int creation_status(char *out, size_t capacity) {
    AcquireSRWLockShared(&creation_lock);
    creation_token t = creation_selected;
    int n = snprintf(
            out, capacity,
            "schema=2 started=%ld enabled=%ld closing=%ld count=%u parts=%u failures=%llu first_error=%x dropped=%llu open=%llu peak=%llu restore_open=%llu restore_failures=%llu owned=%x handle=%016llx state=%u phase1=%llu phase2=%llu builder_order=%llu builder_runtime=%016llx thread=%u object=%016llx runtime=%016llx controller=%016llx agent=%016llx generate=%u initialize=%u pilot=%u navigation=%u agent_calls=%u setter=%u sector_pose_supported=0 enrollment_supported=0 reserved_tick=%llu execution_tick=%llu prior_static=%016llx callback_order=%llu callback_tick=%llu a_closed=%u b_closed=%u a_error=%x b_error=%x static_calls=%u excluded_setters=%u unresolved_setters=%u ancillary_rng=%u foreign_callbacks=%u whole_rng_supported=0 true_owner=%016llx",
            creation_started, creation_enabled, creation_closing, creation_count, CREATION_PARTS,
            creation_failures, creation_first_error, creation_dropped, creation_open, creation_peak,
            creation_restore_open, creation_restore_failures, creation_owned, t.handle, t.state,
            t.phase_order, t.phase2_order, t.builder_order, t.builder_runtime, t.thread, t.object, t.runtime,
            t.controller, t.agent, t.generate_count, t.initialize_count, t.pilot_count, t.navigation_count,
            t.agent_count, t.setter_count, t.reserved_tick, t.execution_tick, t.prior_static,
            t.callback_order, t.callback_tick, t.a_closed, t.b_closed, t.a_error, t.b_error, t.static_count,
            t.excluded_count, t.unresolved_count, t.ancillary_rng, t.foreign_callbacks, t.true_owner);
    ReleaseSRWLockShared(&creation_lock);
    return n > 0 && (size_t)n < capacity ? n : 0;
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
    int n = snprintf(out, capacity, "schema=2 index=%u part=%u complete=%u ", index + 1, part, r.complete);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    char *tail = out + n;
    size_t remaining = capacity - (size_t)n;
    int added = 0;
    if (part == 0) {
        added = snprintf(
                tail, remaining,
                "kind=%u enter=%llu leave=%llu handle=%016llx phase1=%llu parent=%u depth=%u caller=%llx argc=%u result=%016llx result_kind=%u error=%x foreign=%u",
                r.kind, r.enter, r.leave, r.handle, r.phase_order, r.parent, r.depth, r.caller, r.count,
                r.result, r.result_kind, r.error, r.foreign);
    } else if (part == 1) {
        added = snprintf(
                tail, remaining,
                "args=%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx",
                r.args[0], r.args[1], r.args[2], r.args[3], r.args[4], r.args[5], r.args[6], r.args[7],
                r.args[8], r.args[9]);
    } else if (part == 2 || part == 3) {
        const creation_snapshot *s = part == 2 ? &r.before : &r.after;
        added = snprintf(
                tail, remaining,
                "thread=%u ui=%u main=%u tls=%016llx view=%u time=%016llx rng_pointer=%016llx rng=%016llx read=%u write=%u reads=%x stable=%u object=%016llx runtime=%016llx controller=%016llx controller_type=%016llx controller_owner=%016llx slots=%016llx controller_agent=%016llx agent=%016llx agent_owner=%016llx timer=%016llx c0=%016llx c8=%08llx d0=%016llx direct_reads=%x identity_recorded=%u identity_stable=%u",
                s->thread, s->ui, s->main, s->tls, s->view, s->time, s->rng_pointer, s->rng, s->read,
                s->write, s->reads, s->stable, s->object, s->runtime, s->controller, s->controller_type,
                s->controller_owner, s->slots, s->controller_agent, s->agent, s->agent_owner, s->timer,
                s->cache_time, s->cache_index, s->other_time, s->direct_reads, s->identity.recorded,
                s->identity.stable);
    } else if (part >= 4 && part <= 7) {
        const creation_snapshot *s = part < 6 ? &r.before : &r.after;
        const registry_presence_sample *a = (part & 1) ? &s->identity.second : &s->identity.first;
        added = snprintf(
                tail, remaining,
                "object=%016llx type=%llx actual=%016llx object_state=%u owner_getter=%llx owner=%016llx owner_state=%u controller=%016llx controller_type=%llx controller_owner=%016llx controller_state=%u slots=%016llx agent=%016llx agent_owner=%016llx agent_state=%u reads=%x raw_type=%016llx raw_owner_getter=%016llx raw_controller_type=%016llx",
                a->object, a->type, a->actual, a->object_state, a->owner_getter, a->owner, a->owner_state,
                a->controller, a->controller_type, a->controller_owner, a->controller_state, a->slots,
                a->agent, a->agent_owner, a->agent_state, a->reads, a->raw_type, a->raw_owner_getter,
                a->raw_controller_type);
    } else if (part >= 8 && part <= 15) {
        const creation_snapshot *s = part < 12 ? &r.before : &r.after;
        unsigned piece = (part - 8) % 4;
        const unsigned char *raw = piece < 2 ? s->navigation[piece] : s->parameters[piece - 2];
        const char *hex = "0123456789abcdef";
        if (remaining < 837) {
            return 0;
        }
        memcpy(tail, "raw=", 4);
        for (unsigned i = 0; i < 416; i++) {
            tail[4 + 2 * i] = hex[raw[i] >> 4];
            tail[5 + 2 * i] = hex[raw[i] & 15];
        }
        tail[836] = 0;
        added = 836;
    } else if (part == 16) {
        added = snprintf(
                tail, remaining,
                "verified=%llx source=%u pc=%llx context_pc=%llx entity=%016llx depth=%u reads=%x script_hash=%016llx script=%s",
                r.range_verified, r.range_source, r.range_pc, r.range_context_pc, r.range_entity,
                r.range_depth, r.range_reads, r.range_script_hash,
                r.range_script[0] ? r.range_script : "none");
    } else {
        added = snprintf(
                tail, remaining,
                "stage=%u subject=%u proposed_type=%llx published_before=%016llx published_after=%016llx rng_before=%016llx rng_after=%016llx reads=%x",
                r.stage, r.subject, r.proposed_type, r.published_before, r.published_after, r.rng_before,
                r.rng_after, r.aux_reads);
    }
    return added > 0 && (size_t)added < remaining ? n + added : 0;
}
