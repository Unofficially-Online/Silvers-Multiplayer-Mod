/* Gravidar, part: the fixture actors' contact sets and unit times, and their registration. */

/* A non-NULL contact vector's begin, end and capacity; 0 when unreadable or malformed. */
static int gravidar_vector_bounds(const void *vector, uintptr_t bounds[3]) {
    return read_local(vector, bounds, 3 * sizeof(uintptr_t)) && bounds[1] >= bounds[0] &&
           bounds[2] >= bounds[1] && !(bounds[0] & 7) && !((bounds[1] - bounds[0]) & 7) &&
           !((bounds[2] - bounds[0]) & 7) && (bounds[0] || (!bounds[1] && !bounds[2]));
}
static int gravidar_read_contacts(const void *vector, gravidar_contacts *out) {
    uintptr_t bounds[3];
    memset(out, 0, sizeof(*out));
    if (!vector) {
        return 1; /* Optional secondary vector is absent. */
    }
    if (!gravidar_vector_bounds(vector, bounds)) {
        return 0;
    }
    /* Rows of a watched unit: a crowded one is shown truncated, it does not stop the gate. */
    uint64_t real = (bounds[1] - bounds[0]) / 8;
    if (real > GRAVIDAR_CONTACT_LIMIT) {
        ++gravidar_contacts_truncated;
    }
    unsigned count = real > GRAVIDAR_CONTACT_LIMIT ? GRAVIDAR_CONTACT_LIMIT : (unsigned)real;
    if (count && !read_local((void *)bounds[0], out->ids, count * 8)) {
        return 0;
    }
    for (unsigned i = 0; i < count; i++) {
        if (!out->ids[i]) {
            return 0;
        }
    }
    out->present = 1;
    out->count = count;
    return 1;
}
/* The contact vector in place, no copy: its first ID and count; 0 when empty, malformed, or its first or
 * last ID unreadable or 0 (sorted ascending: a 0 would be first). The caller holds the unit's lock. */
static int gravidar_contact_span(const void *vector, const uint64_t **ids, size_t *count) {
    uintptr_t bounds[3];
    uint64_t low = 0, high = 0;
    if (!gravidar_vector_bounds(vector, bounds) || bounds[1] == bounds[0]) {
        return 0;
    }
    size_t n = (bounds[1] - bounds[0]) / 8;
    if (!read_local((void *)bounds[0], &low, 8) || !read_local((void *)(bounds[1] - 8), &high, 8) || !low ||
        !high) {
        return 0;
    }
    *ids = (const uint64_t *)bounds[0];
    *count = n;
    return 1;
}
static int gravidar_snapshot_contacts(gravidar_sample *s, void *unit, void *result, int after) {
    unsigned char *u = unit, *r = result;
    void *secondary = NULL, *added = NULL;
    /* The native apply function uses this same lock for these vectors. It is
     * released before calling the original; the observer never changes a set. */
    EnterCriticalSection((CRITICAL_SECTION *)(u + X4_OFF_GRAVIDAR_UNIT_LOCK));
    int ok = read_local(u + 0x98, &secondary, 8) &&
             gravidar_read_contacts(u + X4_OFF_ACTIVE_GRAVIDAR_UNIT_CONTACTS, &s->contacts[after ? 4 : 0]) &&
             gravidar_read_contacts(secondary, &s->contacts[after ? 5 : 1]);
    if (after) {
        ok = ok && x4_active_gravidar_unit_read_added_secondary_contacts_at(u, &added, 8) &&
             gravidar_read_contacts(u + X4_OFF_ACTIVE_GRAVIDAR_UNIT_ADDED_CONTACTS, &s->contacts[6]) &&
             gravidar_read_contacts(added, &s->contacts[7]);
    }
    LeaveCriticalSection((CRITICAL_SECTION *)(u + X4_OFF_GRAVIDAR_UNIT_LOCK));
    if (!after) {
        ok = ok && result &&
             gravidar_read_contacts(r + X4_OFF_GRAVIDAR_SCAN_ENTRY_CONTACTS, &s->contacts[2]) &&
             gravidar_read_contacts(r + X4_OFF_GRAVIDAR_SCAN_ENTRY_SECOND_CONTACTS, &s->contacts[3]);
    }
    return ok;
}
/* keep=1: a hot joiner's fixture actor (session/snapshot_fixture.h) keeps its loaded times. */
static unsigned gravidar_kept;
static int gravidar_initialize_unit_with(unsigned actor, void *unit, double time, int keep) {
    void *vtable;
    uint64_t id;
    if (!actor_is_ship(actor) || !isfinite(time) || !read_local(unit, &vtable, 8) ||
        vtable != X4P(X4_RVA_ACTIVE_GRAVIDAR_UNIT_VTABLE) ||
        !x4_gravidar_unit_read_owner_id_at(unit, &id, 8) || !id || id != actor_ids[actor - 1]) {
        return 0;
    }
    if (gravidar_initialized[actor - 1]) {
        return gravidar_initialized[actor - 1] == unit;
    }
    if (keep) {
        gravidar_initialized[actor - 1] = unit;
        ++gravidar_kept;
        return 1;
    }
    EnterCriticalSection((CRITICAL_SECTION *)((unsigned char *)unit + X4_OFF_GRAVIDAR_UNIT_LOCK));
    memcpy(gravidar_initial_before[actor - 1],
           (unsigned char *)unit + X4_OFF_ACTIVE_GRAVIDAR_UNIT_LAST_SCAN_TIME, 24);
    double times[3] = {time - gate_step_dt(), time - gate_step_dt(), time};
    memcpy((unsigned char *)unit + X4_OFF_ACTIVE_GRAVIDAR_UNIT_LAST_SCAN_TIME, times, 24);
    memcpy(gravidar_initial_after[actor - 1], times, 24);
    LeaveCriticalSection((CRITICAL_SECTION *)((unsigned char *)unit + X4_OFF_GRAVIDAR_UNIT_LOCK));
    gravidar_initialized[actor - 1] = unit;
    ++gravidar_inits;
    return 1;
}
__attribute__((unused)) static int gravidar_initialize_unit(unsigned actor, void *unit, double time) {
    return gravidar_initialize_unit_with(actor, unit, time, 0);
}  /* tests */
static int gravidar_register_with(unsigned actor, int keep) {
    if (!gravidar_initial || gravidar_initialized[actor - 1]) {
        return 1;
    }
    void *worker = *(void **)(X4P(X4_RVA_GRAVIDAR_INSTANCE));
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    double time;
    if (!worker || !tls || !tls[0] || GetCurrentThreadId() != ui_thread ||
        !read_local((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_GAME_TIME, &time, 8) || !isfinite(time)) {
        return 0;
    }
    unsigned char *w = worker;
    EnterCriticalSection((CRITICAL_SECTION *)(w + X4_OFF_GRAVIDAR_READY_LOCK));
    int ready = w[X4_OFF_GRAVIDAR_IDLE] == 1;
    LeaveCriticalSection((CRITICAL_SECTION *)(w + X4_OFF_GRAVIDAR_READY_LOCK));
    if (!ready) {
        return 0;
    }
    uint64_t id = actor_ids[actor - 1];
    CRITICAL_SECTION *bucket = (CRITICAL_SECTION *)(w + X4_OFF_GRAVIDAR_BUCKET_LOCKS + (id & 255) * 0x28);
    EnterCriticalSection(bucket);
    typedef void *(*lookup_fn)(void *, uint64_t);
    void *unit = ((lookup_fn)(X4P(X4_RVA_GRAVIDAR_FIND_UNIT)))(worker, id);
    int ok = unit && gravidar_initialize_unit_with(actor, unit, time, keep);
    LeaveCriticalSection(bucket);
    return ok;
}
static int gravidar_register(unsigned actor) {
    return gravidar_register_with(actor, 0);
}
