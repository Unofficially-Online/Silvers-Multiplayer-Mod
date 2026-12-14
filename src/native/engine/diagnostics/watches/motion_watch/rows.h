/* Motion watch, part: the MOTION_WATCH row text and the MOTION_DIGEST row (FNV-1a 32 per field group).
 * Tools parse both by their keys. */

static int motion_watch_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_watch_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_watch_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_WATCH_RING && index < (uint64_t)(count - (LONG64)MOTION_WATCH_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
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
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_int(&row, "attention", r->attention);
    status_hex_digits(&row, "ctrl", r->ctrl_vt, 8);
    status_hex_digits(&row, "model", r->model_vt, 8);
    status_uint(&row, "flags", r->flags);
    status_text(&row, "cur", cur);
    status_text(&row, "prev", prev);
    status_text(&row, "cache", cache);
    status_text(&row, "target", target);
    status_text(&row, "target_ref", target_ref);
    status_uint(&row, "path", r->path_count);
    status_text(&row, "path0", path0);
    status_key(&row, "path0_ref");
    status_append_text(&row, path_ref);
    status_append_text(&row, "/");
    status_append_uint(&row, r->path_conn);
    status_text(&row, "model_ext", model_ext);
    status_text(&row, "agent_ext", agent_ext);
    status_uint(&row, "formation", r->formation);
    status_text(&row, "leader", leader);
    status_text(&row, "leader_ext", leader_ext);
    status_text(&row, "ship_ext", ship_ext);
    status_uint(&row, "wingmen", r->wingmen);
    status_text(&row, "wingman0", wingman0);
    status_text(&row, "fp", fp);
    status_text(&row, "parent", parent);
    status_text(&row, "dock", r->dock[0] ? r->dock : "-");
    status_key(&row, "spline");
    status_append_uint(&row, r->spline_count[0]);
    status_append_text(&row, "/");
    status_append_uint(&row, r->spline_count[1]);
    status_append_text(&row, "/");
    status_append_hex_digits(&row, r->spline_segments, 8);
    status_append_text(&row, "/");
    status_append_hex_digits(&row, r->spline_core, 8);
    status_append_text(&row, "/");
    status_append_text(&row, progress);
    status_uint(&row, "requests", r->spline_requests);
    status_key(&row, "obstacles");
    status_append_uint(&row, r->spline_obstacles);
    status_append_text(&row, "/");
    status_append_hex64(&row, r->spline_obstacle_time);
    status_key(&row, "flight");
    status_append_uint(&row, r->flight_obstacles);
    status_append_text(&row, "/");
    status_append_hex64(&row, r->flight_avoid_time);
    status_append_text(&row, "/");
    status_append_text(&row, angles);
    status_text(&row, "contacts", contacts);
    status_text(&row, "contact_fnv", fnvs);
    status_text(&row, "wings", wings);
    status_key(&row, "pt_map");
    status_append_text(&row, pt_map);
    status_append_text(&row, model_raw);
    return status_end(&row);
}
/* FNV-1a 32 of field groups (motion_fnv, above); references by their fields (no struct padding). */
static uint32_t motion_fnv_ref(uint32_t h, motion_ref_t r) {
    h = motion_fnv(h, &r.key, 8);
    h = motion_fnv(h, &r.klass, 4);
    h = motion_fnv(h, &r.depth, 4);
    return motion_fnv(h, &r.type, 4);
}
/* motion_watch_digest's fields segments= to flight=. */
static void motion_watch_digest_spline(status_row *row, const motion_watch_row_t *r, uint32_t basis) {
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
    status_hex_digits(row, "segments", segments, 8);
    status_hex_digits(row, "spline", core, 8);
    status_hex_digits(row, "requests", requests, 8);
    status_hex_digits(row, "obstacles", obstacles, 8);
    status_hex_digits(row, "flight", flight, 8);
}
static int motion_watch_digest(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_watch_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_watch_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_WATCH_RING && index < (uint64_t)(count - (LONG64)MOTION_WATCH_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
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
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_int(&row, "attention", r->attention);
    status_hex_digits(&row, "ctrl", r->ctrl_vt, 8);
    status_hex_digits(&row, "model", r->model_vt, 8);
    status_uint(&row, "flags", r->flags);
    status_text(&row, "parent", parent);
    status_hex_digits(&row, "cur", motion_fnv(basis, r->slot[now], 0x60), 8);
    status_hex_digits(&row, "prev", motion_fnv(basis, r->slot[now ^ 1u], 0x60), 8);
    status_hex_digits(&row, "cache", motion_fnv(basis, r->cache, 0x40), 8);
    status_hex_digits(&row, "target", target, 8);
    status_hex_digits(&row, "path", path, 8);
    status_hex_digits(&row, "model_ext", model, 8);
    status_hex_digits(&row, "agent", agent, 8);
    status_hex_digits(&row, "leader", leader, 8);
    status_hex_digits(&row, "fp", motion_fnv(basis, r->fp, 48), 8);
    status_hex_digits(&row, "dock", motion_fnv(basis, r->dock, strlen(r->dock)), 8);
    motion_watch_digest_spline(&row, r, basis);
    status_hex_digits(&row, "slotx", r->slotx[now], 8);
    return status_end(&row);
}
