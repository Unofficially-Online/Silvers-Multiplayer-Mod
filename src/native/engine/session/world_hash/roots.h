/* World census part, kept C: a capture's rows hashed into the four roots, and the roots' end. Included by
 * session/world_hash.h and (Rust build) session/world_hash/c_kept.h. */

/* Discards an open capture: its roots start empty again. The items keep the hashes of the parts already read,
 * which only the next capture's changed= count sees. */
static void world_capture_discard(void) {
    if (!world_capture_is_open) {
        return;
    }
    unsigned char scratch[32];
    for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
        if (world_sha_roots[d]) {
            BCryptFinishHash(world_sha_roots[d], scratch, 32, 0);
        }
    }
    world_capture_is_open = 0;
}
/* Items [next, end) at tick. A part that is not the last checks the bank phase after itself; the last part's
 * is close's. */
static int world_capture_run(uint64_t tick, unsigned end) {
    const world_hash_find_fn find = world_capture_find;
    const unsigned total = world_capture_total;
    world_hash_stage = "capture_order";
    if (!world_capture_is_open || end < world_capture_next || end > total || tick < world_capture_last) {
        return 0;
    }
    if (tick != world_capture_last) { /* a later part: the shield clock of its own tick */
        if (!world_capture_shield_time()) {
            return 0;
        }
        world_capture_last = tick;
    }
    world_hash_stage = "initialization";
    void *map = *(void **)(X4P(0x6cf1500));
    if (!map) {
        return 0;
    }
    world_view_anchor_read();
    world_hash_stage = "bank_phase_before";
    if (!world_banks_read(&world_banks_before)) {
        return 0;
    }
    /* Aggregate buffers contain only savedID + per-domain SHA, little endian. */
    unsigned char aggregate[WORLD_HASH_DOMAINS][40960];
    unsigned used = 0, watch = world_capture_watch;
    for (unsigned i = world_capture_next; i < end; i++) {
        world_hash_item *item = world_hash_item_at(i);
        unsigned char previous[WORLD_HASH_DOMAINS][32];
        unsigned char previous_raw[WORLD_NAV_RAW_BYTES], previous_raw_length = item->nav_raw_length;
        memcpy(previous_raw, item->nav_raw, sizeof(previous_raw));
        world_hash_failure_id = item->saved;
        memcpy(previous, item->hash, sizeof(previous));
        world_hash_data data[WORLD_HASH_DOMAINS] = {0};
        unsigned char *object = item->runtime ? find(map, item->runtime, 4)
                                              : NULL; /* runtime 0: a joiner's row of a gone object */
        if (!world_hash_record(item, data, object)) {
            return 0;
        }
        if (world_hash_member_note) {
            world_hash_member_note(tick, item, object);
        }
        if (data[3].length < 16 || data[3].length - 16 > WORLD_TIMING_BYTES) {
            world_hash_stage = "timing_schema";
            return 0;
        }
        item->timing_length = (unsigned char)(data[3].length - 16);
        memcpy(item->timing, data[3].data, item->timing_length);
        /* Retain the exact canonical bytes used in this scan, never a later
         * reread which could diagnose a different state than the SHA record. */
        if (watch < world_hash_watch_count && world_hash_watches[watch].saved == item->saved) {
            world_hash_watches[watch].runtime = item->runtime;
            world_hash_watches[watch].object = object;
            memcpy(world_hash_watches[watch].data, data, sizeof(data));
            ++watch;
        }
        for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
            if (BCryptHashData(world_sha_row, data[d].data, data[d].length, 0) < 0 ||
                BCryptFinishHash(world_sha_row, item->hash[d], 32, 0) < 0) {
                return 0;
            }
            memcpy(aggregate[d] + used, &item->saved, 8);
            memcpy(aggregate[d] + used + 8, item->hash[d], 32);
        }
        if (world_hash_after_item) {
            world_hash_after_item(tick, item, object);
        }
        if (world_nav_build_ok && item->nav_raw_length == WORLD_NAV_RAW_BYTES) {
            world_nav_build[world_nav_build_count++] = i;
        }
        used += 40;
        if (!world_hash_scans || memcmp(previous, item->hash, sizeof(previous)) ||
            previous_raw_length != item->nav_raw_length ||
            memcmp(previous_raw, item->nav_raw, item->nav_raw_length)) {
            world_hash_changed[world_hash_changes++] = i;
        }
        if (used == sizeof(aggregate[0]) || i + 1 == end) {
            for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
                if (BCryptHashData(world_sha_roots[d], aggregate[d], used, 0) < 0) {
                    return 0;
                }
            }
            used = 0;
        }
    }
    world_capture_watch = watch;
    world_capture_next = end;
    if (end < total) {
        world_hash_stage = "bank_phase_after";
        if (!world_banks_read(&world_banks_after) ||
            memcmp(&world_banks_before, &world_banks_after, sizeof(world_banks_before))) {
            return 0;
        }
    }
    return 1;
}
static int world_capture_close(uint64_t tick) {
    const unsigned total = world_capture_total, schema = world_hash_schema;
    world_hash_stage = "capture_order";
    if (!world_capture_is_open || world_capture_next != total) {
        return 0;
    }
    world_capture_is_open = 0;
    if (world_capture_watch != world_hash_watch_count) {
        world_hash_failure_id = world_hash_watches[world_capture_watch].saved;
        world_hash_stage = "watch_identity_missing";
        return 0;
    }
    world_hash_stage = "bank_phase_after";
    if (!world_banks_read(&world_banks_after) ||
        memcmp(&world_banks_before, &world_banks_after, sizeof(world_banks_before))) {
        return 0;
    }
    char roots[WORLD_HASH_DOMAINS][65];
    unsigned char raw[32];
    for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
        if (BCryptFinishHash(world_sha_roots[d], raw, 32, 0) < 0) {
            return 0;
        }
        hex32(raw, roots[d]);
    }
    world_hash_tick = tick;
    ++world_hash_scans;
    world_hash_failure_id = 0;
    world_hash_stage = "complete";
    if (world_static_now && world_static_sink && world_static_used) {
        world_static_sink(world_static_buffer, (int)world_static_used);
    }
    world_static_now = 0;
    world_static_used = 0;
    if (schema == 2) {
        if (world_nav_build_ok && world_capture_next == total) {
            world_nav_build_publish();
        } else if (!world_nav_index_rebuild(total)) {
            return 0;
        }
    }
    /* objects counts saved plus created rows; created= appears only when
     * created identities are enabled, so default captures are unchanged. */
    char created[32] = "";
    if (world_hash_created) {
        snprintf(created, sizeof(created), " created=%u", world_hash_created_count);
    }
    snprintf(world_hash_state, sizeof(world_hash_state), "WORLD_IMPORTED_%u:%llu:%u:%s:%s:%s:%s", schema,
             (unsigned long long)tick, total, roots[0], roots[1], roots[2], roots[3]);
    snprintf(
            world_hash_summary, sizeof(world_hash_summary),
            "tick=%llu objects=%u present=%u changed=%u unknown_class=%u unknown_motion=%u unknown_references=%u%s state=%s",
            (unsigned long long)tick, total, world_hash_alive, world_hash_changes, world_hash_class_unknown,
            world_hash_motion_unknown, world_hash_parent_unknown, created, world_hash_state);
    return 1;
}
