/* World census part: open, run, close; full and spread captures; the dead and camera anchor finds. Included
 * by session/world_hash.h only. */

/* Nav-only hash (diagnostic, native_gate_world_nav_stride = N; schema 2 only): every N ticks the navigation
 * parts the last capture read are read again with the same checks and encoding and hashed per item: saved
 * key, a marker (0 gone, 1 another controller, 2 navigation), the timing and motion tuples and the encoding's
 * flags. Nothing is written and no engine function but the object find is called. */
static unsigned *world_nav_index, world_nav_index_count, world_nav_index_capacity;
static uint64_t world_nav_hashes, world_nav_gone, world_nav_moved, world_nav_last_us, world_nav_max_us;
static const char *world_nav_stage = "idle";
static BCRYPT_HASH_HANDLE world_sha_nav;
static int world_nav_index_rebuild(unsigned total);
/* The index a capture builds as it reads its items, in item order, so the close need not walk every item
 * again; without its buffer the close rebuilds it as before. */
static unsigned *world_nav_build, world_nav_build_count, world_nav_build_capacity;
static int world_nav_build_ok;
static void world_nav_build_open(unsigned total) {
    world_nav_build_ok = 0;
    world_nav_build_count = 0;
    if (total > world_nav_build_capacity) {
        if (world_nav_build) {
            VirtualFree(world_nav_build, 0, MEM_RELEASE);
        }
        world_nav_build_capacity = total + WORLD_HASH_CREATED_MAX;
        world_nav_build = VirtualAlloc(NULL, sizeof(*world_nav_build) * world_nav_build_capacity,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!world_nav_build) {
            world_nav_build_capacity = 0;
            return;
        }
    }
    world_nav_build_ok = world_nav_build != NULL;
}
static void world_nav_build_publish(void) {
    unsigned *index = world_nav_index, capacity = world_nav_index_capacity;
    world_nav_index = world_nav_build;
    world_nav_index_capacity = world_nav_build_capacity;
    world_nav_index_count = world_nav_build_count;
    world_nav_build = index;
    world_nav_build_capacity = index ? capacity : 0;
    world_nav_build_count = 0;
    world_nav_build_ok = 0;
}
static world_hash_item *world_hash_item_at(unsigned index) {
    return world_hash_created_count && index >= world_hash_count
                   ? &world_hash_created[index - world_hash_count]
                   : &world_hash_items[index];
}
/* A dead object is gone for the census: X4's kill ends it the same tick on every client, but it leaves the ID
 * map only when its last handle goes, and a client's own UI holds handles. So a mapped object whose lifecycle
 * is 2 reads absent. IDs are never recycled (determinism/creation/runtime_ids.h). */
static world_hash_find_fn world_hash_find_raw;
static uint64_t world_hash_dead_skipped;
/* X4's camera anchor (the save's <cameraanchor>) belongs to each client's own view: the camera views connect
 * it under what each player watches. So the census reads it, its children and theirs as absent, at every
 * capture part. Linux: the same rule in linux/gate_world.h. */
#define WORLD_UNIVERSE 0x3d198f8u /* g_Universe */
#define WORLD_CAMERA_ANCHOR 0x428u /* Universe: the camera anchor scene */
#define WORLD_VIEW_DEPTH 3u /* the anchor, its children and theirs */
static unsigned char *world_view_anchor; /* the capture part's camera anchor; NULL: none */
static uint64_t world_view_left;
static void world_view_anchor_read(void) {
    unsigned char *universe = NULL, *anchor = NULL;
    world_view_anchor = image && world_hash_reader(X4P(WORLD_UNIVERSE), &universe, 8) && universe &&
                                        world_hash_reader(universe + WORLD_CAMERA_ANCHOR, &anchor, 8)
                                ? anchor
                                : NULL;
}
static int world_view_local(unsigned char *object) {
    unsigned char *at = object;
    for (unsigned depth = 0; at && depth < WORLD_VIEW_DEPTH; depth++) {
        if (at == world_view_anchor) {
            return 1;
        }
        if (depth + 1 < WORLD_VIEW_DEPTH && !world_hash_reader(at + 0x70, &at, 8)) {
            return 0;
        }
    }
    return 0;
}
static void *world_hash_find_live(void *map, uint64_t id, unsigned mode) {
    unsigned char *object = world_hash_find_raw ? world_hash_find_raw(map, id, mode) : NULL, life = 0;
    if (object && world_hash_reader(object + 0xd3, &life, 1) && life == 2) {
        ++world_hash_dead_skipped;
        return NULL;
    }
    if (object && world_view_anchor && world_view_local(object)) {
        ++world_view_left;
        return NULL;
    }
    return object;
}
/* A capture runs in three phases: world_capture_open (checks, created rows taken up, counters),
 * world_capture_run (items [next, end) at one tick) and world_capture_close (watches, bank phase, roots,
 * state). A full capture runs the three at one tick; the spread census reads parts of the items over several
 * ticks into the same roots in the same order. */
/* The open capture's find (world_hash_find_live over world_hash_find_raw). */
static world_hash_find_fn world_capture_find;
static unsigned world_capture_total, world_capture_next, world_capture_watch;
static uint64_t world_capture_last; /* the tick of the open capture's latest part */
static int world_capture_is_open;
static int world_capture_shield_time(void) {
    if (!shield_canonical) {
        return 1;
    }
    world_hash_stage = "shield_time";
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return tls && tls[0] && read_local((unsigned char *)tls[0] + 0x300, &shield_canonical_now, 8) &&
           isfinite(shield_canonical_now);
}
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
/* Below: the census record's writer reads the published capture until it is done. */
static void world_record_join(void);
static int world_capture_open(uint64_t tick, unsigned schema, world_hash_find_fn find, int spread) {
    world_record_join();
    world_capture_discard();
    world_hash_find_raw = find;
    world_capture_find = world_hash_find_live;
    world_hash_stage = "schema";
    if ((schema != 1 && schema != 2) || (world_hash_scans && schema != world_hash_schema)) {
        return 0;
    }
    world_static_now = 0;
    world_static_used = 0;
    world_static_tick = tick;
    for (unsigned i = 0; i < world_static_nticks; i++) {
        if (world_static_ticks[i] == tick) {
            world_static_now = 1;
        }
    }
    /* The per-item observers (motion watch zones, hybrid census) and WORLD_STATIC rows describe one tick: no
     * spread with them. */
    if (spread && (world_static_nticks || world_hash_member_note || world_hash_after_item)) {
        world_hash_stage = "spread_observers";
        return 0;
    }
    world_hash_schema = schema;
    if (!world_capture_shield_time()) {
        return 0;
    }
    world_hash_stage = "nav_layout_pins";
    if (schema == 2 && !world_nav_layout_pins()) {
        return 0;
    }
    world_hash_stage = "initialization";
    if (!world_hash_items && !world_hash_init()) {
        return 0;
    }
    void *map = *(void **)(X4P(0x6cf1500));
    if (!map || world_hash_failures || (world_hash_scans && tick <= world_hash_tick)) {
        return 0;
    }
    world_view_anchor_read();
    if (world_hash_created) {
        world_hash_stage = "created_rows";
        if (!created_capture_rows(world_capture_find, map, world_hash_created, &world_hash_created_count,
                                  WORLD_HASH_CREATED_MAX)) {
            return 0;
        }
    }
    world_capture_total = world_hash_count + world_hash_created_count;
    world_capture_next = world_capture_watch = 0;
    world_capture_last = tick;
    world_hash_changes = world_hash_alive = world_hash_class_unknown = world_hash_motion_unknown =
            world_hash_parent_unknown = 0;
    if (schema == 2) {
        world_nav_build_open(world_capture_total);
    }
    world_capture_is_open = 1;
    return 1;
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
/* Spread cycles dropped by a full capture or a new cycle (none in a session). */
static uint64_t world_spread_cancels;
static int world_hash_capture_with(uint64_t tick, unsigned schema, world_hash_find_fn find) {
    if (world_capture_is_open) {
        ++world_spread_cancels;
    }
    const int ok = world_capture_open(tick, schema, find, 0) &&
                   world_capture_run(tick, world_capture_total) && world_capture_close(tick);
    if (!ok) {
        world_capture_discard();
    }
    return ok;
}
static int world_hash_capture(uint64_t tick, unsigned schema) {
    return world_hash_capture_with(tick, schema, (world_hash_find_fn)(X4P(0xced70)));
}
/* Spread census (native_gate_world_hash_spread = K ticks, on): the capture published at stride tick P is read
 * in parts over the ticks max(2, P-K+1) .. P, in the capture's order, into the same four roots, so no client
 * stalls for a whole capture in one step. Each object is read at its part's tick, the same on every client:
 * not a snapshot of P. finish (a hot join's save tick) reads the rest at once and publishes at T. A spread
 * cycle refuses the per-item observers and WORLD_STATIC. */
static uint64_t world_spread_first, world_spread_publish, world_spread_cycles, world_spread_early,
        world_spread_parts;
static uint64_t world_spread_part_us, world_spread_part_max_us, world_spread_cycle_max_us,
        world_spread_sum_us, world_spread_cycle_us;
static int world_spread_step(uint64_t tick, uint64_t first, uint64_t publish, int finish, unsigned schema,
                             world_hash_find_fn find, int *published) {
    *published = 0;
    LARGE_INTEGER start;
    QueryPerformanceCounter(&start);
    world_hash_stage = "spread_cycle";
    if (first < 2 || publish < first || tick < first || tick > publish) {
        return 0;
    }
    if (tick == first) {
        if (world_capture_is_open) {
            ++world_spread_cancels;
        }
        if (!world_capture_open(tick, schema, find, 1)) {
            world_capture_discard();
            return 0;
        }
        world_spread_first = first;
        world_spread_publish = publish;
        world_spread_sum_us = 0;
    } else if (!world_capture_is_open || world_spread_first != first || world_spread_publish != publish ||
               schema != world_hash_schema) {
        return 0;
    }
    const uint64_t total = world_capture_total, span = publish - first + 1;
    const unsigned end =
            finish || tick == publish ? (unsigned)total : (unsigned)(total * (tick - first + 1) / span);
    if (!world_capture_run(tick, end)) {
        world_capture_discard();
        return 0;
    }
    if (end == total) {
        if (!world_capture_close(tick)) {
            return 0;
        }
        *published = 1;
        ++world_spread_cycles;
        if (tick != publish) {
            ++world_spread_early;
        }
    }
    LARGE_INTEGER stop, frequency;
    QueryPerformanceCounter(&stop);
    QueryPerformanceFrequency(&frequency);
    const uint64_t us = frequency.QuadPart
                                ? (uint64_t)((stop.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                                : 0;
    ++world_spread_parts;
    world_spread_part_us = us;
    if (us > world_spread_part_max_us) {
        world_spread_part_max_us = us;
    }
    world_spread_sum_us += us;
    if (*published) {
        world_spread_cycle_us = world_spread_sum_us;
        if (world_spread_sum_us > world_spread_cycle_max_us) {
            world_spread_cycle_max_us = world_spread_sum_us;
        }
    }
    return 1;
}
/* WORLD_HASH_SPREAD: cycles published (early: at a join's save tick), parts read, part and cycle times (a
 * cycle's sum is what one full capture costs this PC), the open cycle, and the rows read absent as the camera
 * anchor's. */
static int world_spread_status(char *out, size_t capacity) {
    return snprintf(
            out, capacity,
            "cycles=%llu early=%llu cancels=%llu parts=%llu part_us=%llu max_part_us=%llu cycle_us=%llu max_cycle_us=%llu "
            "open=%d first=%llu publish=%llu next=%u/%u view_left=%llu",
            (unsigned long long)world_spread_cycles, (unsigned long long)world_spread_early,
            (unsigned long long)world_spread_cancels, (unsigned long long)world_spread_parts,
            (unsigned long long)world_spread_part_us, (unsigned long long)world_spread_part_max_us,
            (unsigned long long)world_spread_cycle_us, (unsigned long long)world_spread_cycle_max_us,
            world_capture_is_open, (unsigned long long)world_spread_first,
            (unsigned long long)world_spread_publish, world_capture_next, world_capture_total,
            (unsigned long long)world_view_left);
}
