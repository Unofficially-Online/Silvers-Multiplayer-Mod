/* Physics trace, part: resolving created keys, the row texts, the status. */

/* ---- Row texts and status ---- */

/* Rows of completed ticks (any with final, at the stop): a body made in a row's own tick gets its created key
 * at that tick's boundary. */
static void ptrace_resolve(ptrace_id *id) {
    if (id->key || !id->runtime) {
        return;
    }
    uint64_t created = created_lookup(id->runtime);
    if (created) {
        id->key = created;
        id->klass = WORLD_KEY_CREATED;
    }
}
static int ptrace_hex(char *out, size_t cap, const uint32_t *words, unsigned n) {
    int k = 0;
    for (unsigned i = 0; i < n && (size_t)k + 9 < cap; i++) {
        k += snprintf(out + k, cap - (size_t)k, "%08x", words[i]);
    }
    return k;
}
/* One PHYSICS_STEP, _BODY, _CONTACT or _CHILD row; "evicted=1" when the ring has dropped it. */
static int ptrace_row(unsigned kind, uint64_t index, int final, char *out, size_t cap) {
    volatile LONG64 *rows = kind == PTRACE_ROW_STEP      ? &ptrace_step_rows
                            : kind == PTRACE_ROW_BODY    ? &ptrace_body_rows
                            : kind == PTRACE_ROW_CONTACT ? &ptrace_contact_rows
                                                         : &ptrace_child_rows;
    uint64_t ring = kind == PTRACE_ROW_STEP      ? PTRACE_STEP_RING
                    : kind == PTRACE_ROW_BODY    ? PTRACE_BODY_RING
                    : kind == PTRACE_ROW_CONTACT ? PTRACE_CONTACT_RING
                                                 : PTRACE_CHILD_RING;
    LONG64 count = InterlockedCompareExchange64(rows, 0, 0);
    int n;
    if (kind > PTRACE_ROW_CHILD || !ptrace_step_ring || (kind == PTRACE_ROW_CHILD && !ptrace_child_ring) ||
        (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)ring && index < (uint64_t)(count - (LONG64)ring)) {
        return (n = snprintf(out, cap, "index=%llu evicted=1", (unsigned long long)index)) > 0 &&
                               (size_t)n < cap
                       ? n
                       : 0;
    }
    if (kind == PTRACE_ROW_STEP) {
        const ptrace_step_row *r = &ptrace_step_ring[index % ring];
        n = snprintf(
                out, cap,
                "index=%llu tick=%llu step=%u scene=%u result=%x det=%u bodies=%u keyed=%u created=%u local=%u missing=%u "
                "size=%llu num=%u manager=%016llx ids=%016llx active=%016llx flags=%016llx shape=%016llx mass=%016llx pre=%016llx post=%016llx "
                "cids=%016llx cshape=%016llx cmass=%016llx cpre=%016llx cpost=%016llx "
                "contacts=%u ckeyed=%u ccreated=%u clocal=%u cforeign=%u flips=%u sensors=%u cset=%016llx corder=%016llx ccset=%016llx",
                (unsigned long long)index, (unsigned long long)r->tick, r->step, r->scene, r->result, r->det,
                r->bodies, r->keyed, r->created, r->local, r->missing, (unsigned long long)r->size, r->num,
                (unsigned long long)r->manager, (unsigned long long)r->ids, (unsigned long long)r->active,
                (unsigned long long)r->flags, (unsigned long long)r->shape, (unsigned long long)r->mass,
                (unsigned long long)r->pre, (unsigned long long)r->post, (unsigned long long)r->cids,
                (unsigned long long)r->cshape, (unsigned long long)r->cmass, (unsigned long long)r->cpre,
                (unsigned long long)r->cpost, r->contacts, r->ckeyed, r->ccreated, r->clocal, r->cforeign,
                r->flips, r->sensors, (unsigned long long)r->cset, (unsigned long long)r->corder,
                (unsigned long long)r->ccset);
        return n > 0 && (size_t)n < cap ? n : 0;
    }
    if (kind == PTRACE_ROW_BODY) {
        ptrace_body_row r = ptrace_body_ring[index % ring];
        char pre[PTRACE_WORDS * 8 + 1], post[PTRACE_WORDS * 8 + 1];
        if (!final && r.tick >= stats.issued) {
            return 0;
        }
        ptrace_resolve(&r.id);
        ptrace_hex(pre, sizeof(pre), r.pre, PTRACE_WORDS);
        ptrace_hex(post, sizeof(post), r.post, PTRACE_WORDS);
        n = snprintf(
                out, cap,
                "index=%llu tick=%llu step=%u scene=%u key=%016llx klass=%u which=%u body=%08x active=%08x motion=%u flags=%02x layer=%04x "
                "children=%u shape=%016llx mass=%016llx pre=%s post=%s",
                (unsigned long long)index, (unsigned long long)r.tick, r.step, r.scene,
                (unsigned long long)r.id.key, r.id.klass, r.id.which, r.body_id, r.active, r.motion, r.flags,
                r.layer, r.children, (unsigned long long)r.shape, (unsigned long long)r.mass, pre, post);
        return n > 0 && (size_t)n < cap ? n : 0;
    }
    if (kind == PTRACE_ROW_CHILD) {
        ptrace_child_row r = ptrace_child_ring[index % ring];
        char pose[6 * 8 + 1];
        if (!final && r.tick >= stats.issued) {
            return 0;
        }
        ptrace_resolve(&r.id);
        ptrace_hex(pose, sizeof(pose), r.pose, 6);
        ptrace_id part = {r.part, 0, WORLD_KEY_NONE, 0};
        unsigned klass = WORLD_KEY_NONE;
        if (r.part) {
            part.key = world_identity_key(r.part, &klass);
            part.klass = (uint8_t)klass;
            ptrace_resolve(&part);
        }
        n = snprintf(
                out, cap,
                "index=%llu tick=%llu step=%u scene=%u key=%016llx klass=%u which=%u child=%u/%u class=%08x type=%02x/%02x readable=%u "
                "part=%u:%016llx part_runtime=%llx pose=%s user=%08x",
                (unsigned long long)index, (unsigned long long)r.tick, r.step, r.scene,
                (unsigned long long)r.id.key, r.id.klass, r.id.which, r.index, r.count, r.klass, r.type,
                r.subtype, r.readable, part.klass, (unsigned long long)part.key, (unsigned long long)r.part,
                pose, r.user);
        return n > 0 && (size_t)n < cap ? n : 0;
    }
    ptrace_contact_row r = ptrace_contact_ring[index % ring];
    char settings[7 * 8 + 1];
    if (!final && r.tick >= stats.issued) {
        return 0;
    }
    ptrace_resolve(&r.id[0]);
    ptrace_resolve(&r.id[1]);
    ptrace_hex(settings, sizeof(settings), r.settings, 7);
    n = snprintf(
            out, cap,
            "index=%llu tick=%llu step=%u ord=%u added=%u a=%u:%016llx/%u/%08x/%u b=%u:%016llx/%u/%08x/%u sub=%08x/%08x flip=%u "
            "base=%08x%08x%08x normal=%08x%08x%08x depth=%08x count=%u points=%016llx settings=%s sensor=%u",
            (unsigned long long)index, (unsigned long long)r.tick, r.step, r.ord, r.added, r.id[0].klass,
            (unsigned long long)r.id[0].key, r.id[0].which, r.body_id[0], r.motion[0], r.id[1].klass,
            (unsigned long long)r.id[1].key, r.id[1].which, r.body_id[1], r.motion[1], r.sub[0], r.sub[1],
            r.flip, r.base[0], r.base[1], r.base[2], r.normal[0], r.normal[1], r.normal[2], r.depth, r.count,
            (unsigned long long)r.points, settings, r.sensor);
    return n > 0 && (size_t)n < cap ? n : 0;
}
/* The status row (gate.physics_trace_status). */
static int ptrace_status(char *out, size_t cap) {
    int n = snprintf(
            out, cap,
            "installed=%d rows=%u frame=%llu steps=%llu native=%llu foreign_steps=%lld contacts=%llu foreign=%lld stray=%llu "
            "step_rows=%lld body_rows=%lld contact_rows=%lld restored=%d stage=%s failures=%lld child_ticks=%u child_from=%u child_rows=%lld saved_rows=%d row_from=%u",
            ptrace_installed, ptrace_row_ticks, (unsigned long long)stats.issued,
            (unsigned long long)ptrace_steps, (unsigned long long)ptrace_native,
            (long long)ptrace_foreign_steps, (unsigned long long)ptrace_contacts, (long long)ptrace_foreign,
            (unsigned long long)ptrace_stray, (long long)ptrace_step_rows, (long long)ptrace_body_rows,
            (long long)ptrace_contact_rows, ptrace_restored, ptrace_stage, (long long)ptrace_failures,
            ptrace_child_ticks, ptrace_child_from, (long long)ptrace_child_rows, ptrace_saved_rows,
            ptrace_row_from);
    return n > 0 && (size_t)n < cap ? n : 0;
}
