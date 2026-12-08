/* Motion watch, part: the MOTION_WATCH row text and the MOTION_DIGEST row (FNV-1a 32 per field group).
 * Tools parse both by their keys. */

static int motion_watch_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_watch_rows, 0, 0);
    int n;
    if (!motion_watch_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_WATCH_RING && index < (uint64_t)(count - (LONG64)MOTION_WATCH_RING)) {
        return (n = snprintf(out, cap, "index=%llu evicted=1", (unsigned long long)index)) > 0 &&
                               (size_t)n < cap
                       ? n
                       : 0;
    }
    const motion_watch_row_t *r = &motion_watch_ring[index % MOTION_WATCH_RING];
    char cur[0xc1], prev[0xc1], cache[0x81], target[0xa1], path0[0xa1], model_ext[0xe1],
            agent_ext[2 * MOTION_AGENT_EXT + 1], leader_ext[2 * MOTION_AGENT_EXT + 1];
    char target_ref[48], path_ref[48], leader[48], wingman0[48], parent[48], ship_ext[11], fp[97];
    motion_watch_hex(fp, r->fp, 48);
    motion_ref_text(wingman0, r->wingman0);
    unsigned now = r->index & 1u;
    motion_watch_hex(ship_ext, r->ship_ext, 5);
    motion_ref_text(parent, r->parent);
    motion_watch_hex(cur, r->slot[now], 0x60);
    motion_watch_hex(prev, r->slot[now ^ 1u], 0x60);
    motion_watch_hex(cache, r->cache, 0x40);
    motion_watch_hex(target, r->target, 0x50);
    motion_watch_hex(path0, r->path0, 0x50);
    motion_watch_hex(model_ext, r->model_ext, 0x70);
    motion_watch_hex(agent_ext, r->agent_ext, MOTION_AGENT_EXT);
    motion_watch_hex(leader_ext, r->leader_ext, MOTION_AGENT_EXT);
    motion_ref_text(target_ref, r->target_ref);
    motion_ref_text(path_ref, r->path_ref);
    motion_ref_text(leader, r->leader);
    char progress[33], angles[17];
    motion_watch_hex(progress, r->spline_progress, 16);
    motion_watch_hex(angles, r->flight_angles, 8);
    char contacts[MOTION_FLIGHT_CONTACTS * 0x101u + 2u];
    size_t cn = 0; /* each contact 0x100 hex digits, ',' between; '-' none */
    for (uint32_t k = 0; k < r->flight_contacts_n && k < MOTION_FLIGHT_CONTACTS; k++) {
        if (k) {
            contacts[cn++] = ',';
        }
        motion_watch_hex(contacts + cn, r->flight_contacts[k], 0x80);
        cn += 0x100u;
    }
    if (!cn) {
        contacts[cn++] = '-';
    }
    contacts[cn] = 0;
    char fnvs[MOTION_FLIGHT_CONTACT_FNV * 9u + 16u];
    size_t fn = 0; /* n:h,h,..; '-' none */
    if (r->flight_contact_fnv_n) {
        fn = (size_t)snprintf(fnvs, sizeof(fnvs), "%u:", r->flight_contact_fnv_n);
        for (uint32_t k = 0; k < r->flight_contact_fnv_n && k < MOTION_FLIGHT_CONTACT_FNV; k++) {
            fn += (size_t)snprintf(fnvs + fn, sizeof(fnvs) - fn, "%s%08x", k ? "," : "",
                                   r->flight_contact_fnv[k]);
        }
    } else {
        fnvs[fn++] = '-';
    }
    fnvs[fn] = 0;
    char wings[8 * 17 + 2];
    size_t wn = 0;
    for (uint32_t k = 0; k < r->wingmen && k < 8u; k++) {
        wn += (size_t)snprintf(wings + wn, sizeof(wings) - wn, "%s%016llx", k ? "," : "",
                               (unsigned long long)r->wings[k]);
    }
    if (!wn) {
        wings[wn++] = '-';
    }
    wings[wn] = 0;
    char pt_map[40];
    static char model_raw[2 * MOTION_MODEL_RAW + 4 * MOTION_BEHAVIOUR_RAW + 64];
    model_raw[0] = 0; /* Steering ships only */
    if (r->model_vt == MOTION_FLIGHT_VTABLE) {
        memcpy(model_raw, " model_raw=", 11);
        motion_watch_hex(model_raw + 11, r->model_raw, MOTION_MODEL_RAW);
        size_t at = 11 + 2 * MOTION_MODEL_RAW;
        memcpy(model_raw + at, " beh=", 5);
        at += 5;
        for (unsigned b = 0; b < 2; b++) {
            if (b) {
                model_raw[at++] = ',';
            }
            if (!r->beh_vt[b]) {
                model_raw[at++] = '-';
                continue;
            }
            at += (size_t)snprintf(model_raw + at, 16, "%x:", r->beh_vt[b]);
            motion_watch_hex(model_raw + at, r->beh_raw[b], MOTION_BEHAVIOUR_RAW);
            at += 2 * MOTION_BEHAVIOUR_RAW;
        }
        model_raw[at] = 0;
    }
    if (r->pt_depth == 0xffu) {
        snprintf(pt_map, sizeof(pt_map), "none/0");
    } else {
        snprintf(pt_map, sizeof(pt_map), "%u/%016llx", r->pt_depth, (unsigned long long)r->pt_owner);
    }
    n = snprintf(
            out, cap,
            "index=%llu tick=%llu saved=%016llx attention=%d ctrl=%08x model=%08x flags=%u cur=%s prev=%s cache=%s target=%s "
            "target_ref=%s path=%u path0=%s path0_ref=%s/%u model_ext=%s agent_ext=%s formation=%u leader=%s leader_ext=%s ship_ext=%s wingmen=%u wingman0=%s fp=%s "
            "parent=%s dock=%s spline=%u/%u/%08x/%08x/%s requests=%u obstacles=%u/%016llx flight=%u/%016llx/%s contacts=%s contact_fnv=%s wings=%s pt_map=%s%s",
            (unsigned long long)index, (unsigned long long)r->tick, (unsigned long long)r->saved,
            r->attention, r->ctrl_vt, r->model_vt, r->flags, cur, prev, cache, target, target_ref,
            r->path_count, path0, path_ref, r->path_conn, model_ext, agent_ext, r->formation, leader,
            leader_ext, ship_ext, r->wingmen, wingman0, fp, parent, r->dock[0] ? r->dock : "-",
            r->spline_count[0], r->spline_count[1], r->spline_segments, r->spline_core, progress,
            r->spline_requests, r->spline_obstacles, (unsigned long long)r->spline_obstacle_time,
            r->flight_obstacles, (unsigned long long)r->flight_avoid_time, angles, contacts, fnvs, wings,
            pt_map, model_raw);
    return n > 0 && (size_t)n < cap ? n : 0;
}
/* FNV-1a 32 of field groups (motion_fnv, above); references by their fields (no struct padding). */
static uint32_t motion_fnv_ref(uint32_t h, motion_ref_t r) {
    h = motion_fnv(h, &r.key, 8);
    h = motion_fnv(h, &r.klass, 4);
    h = motion_fnv(h, &r.depth, 4);
    return motion_fnv(h, &r.type, 4);
}
static int motion_watch_digest(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_watch_rows, 0, 0);
    int n;
    if (!motion_watch_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_WATCH_RING && index < (uint64_t)(count - (LONG64)MOTION_WATCH_RING)) {
        return (n = snprintf(out, cap, "index=%llu evicted=1", (unsigned long long)index)) > 0 &&
                               (size_t)n < cap
                       ? n
                       : 0;
    }
    const motion_watch_row_t *r = &motion_watch_ring[index % MOTION_WATCH_RING];
    const uint32_t basis = 2166136261u;
    unsigned now = r->index & 1u;
    char parent[48];
    motion_ref_text(parent, r->parent);
    uint32_t target = motion_fnv_ref(motion_fnv(basis, r->target, 0x50), r->target_ref);
    uint32_t path = motion_fnv(basis, &r->path_count, 4);
    path = motion_fnv(path, &r->path_conn, 4);
    path = motion_fnv_ref(motion_fnv(path, r->path0, 0x50), r->path_ref);
    uint32_t model = motion_fnv(motion_fnv(basis, &r->model_vt, 4), r->model_ext, 0x70);
    uint32_t agent = motion_fnv(motion_fnv(basis, r->agent_ext, MOTION_AGENT_EXT), r->ship_ext, 5);
    uint32_t leader = motion_fnv(basis, &r->formation, 4);
    leader = motion_fnv_ref(motion_fnv(leader, r->leader_ext, MOTION_AGENT_EXT), r->leader);
    leader = motion_fnv_ref(motion_fnv(leader, &r->wingmen, 4), r->wingman0);
    if (r->wingmen) {
        leader = motion_fnv(leader, r->wings, 8u * (r->wingmen < 8u ? r->wingmen : 8u)); /* the order */
    }
    /* Spline ships (flag 4096): the segments, the rest of the model's state, the request deque's size, the
     * obstacle cache; 0 otherwise. */
    const int spline = (r->flags & 4096u) != 0;
    uint32_t segments =
                     spline ? motion_fnv(motion_fnv(basis, r->spline_count, 8), &r->spline_segments, 4) : 0,
             core = spline ? r->spline_core : 0;
    uint32_t requests = spline ? motion_fnv(basis, &r->spline_requests, 4) : 0;
    uint32_t obstacles =
            spline ? motion_fnv(motion_fnv(basis, &r->spline_obstacles, 4), &r->spline_obstacle_time, 8) : 0;
    /* The Steering model's avoidance cache and constructor draws; 0 for another model class. */
    uint32_t flight = r->model_vt == MOTION_FLIGHT_VTABLE
                              ? motion_fnv(motion_fnv(motion_fnv(basis, &r->flight_obstacles, 4),
                                                      &r->flight_avoid_time, 8),
                                           r->flight_angles, 8)
                              : 0;
    n = snprintf(
            out, cap,
            "index=%llu tick=%llu saved=%016llx attention=%d ctrl=%08x model=%08x flags=%u parent=%s cur=%08x prev=%08x cache=%08x "
            "target=%08x path=%08x model_ext=%08x agent=%08x leader=%08x fp=%08x dock=%08x segments=%08x spline=%08x requests=%08x obstacles=%08x flight=%08x "
            "slotx=%08x",
            (unsigned long long)index, (unsigned long long)r->tick, (unsigned long long)r->saved,
            r->attention, r->ctrl_vt, r->model_vt, r->flags, parent, motion_fnv(basis, r->slot[now], 0x60),
            motion_fnv(basis, r->slot[now ^ 1u], 0x60), motion_fnv(basis, r->cache, 0x40), target, path,
            model, agent, leader, motion_fnv(basis, r->fp, 48), motion_fnv(basis, r->dock, strlen(r->dock)),
            segments, core, requests, obstacles, flight, r->slotx[now]);
    return n > 0 && (size_t)n < cap ? n : 0;
}
