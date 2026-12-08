/* World census part: the nav-only hash between captures. Included by session/world_hash.h only. */

static int world_nav_index_rebuild(unsigned total) {
    world_hash_stage = "nav_index";
    if (total > world_nav_index_capacity) {
        if (world_nav_index) {
            VirtualFree(world_nav_index, 0, MEM_RELEASE);
        }
        world_nav_index_capacity = total + WORLD_HASH_CREATED_MAX;
        world_nav_index = VirtualAlloc(NULL, sizeof(*world_nav_index) * world_nav_index_capacity,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!world_nav_index) {
            world_nav_index_capacity = 0;
            return 0;
        }
    }
    world_nav_index_count = 0;
    for (unsigned i = 0; i < total; i++) {
        if (world_hash_item_at(i)->nav_raw_length == WORLD_NAV_RAW_BYTES) {
            world_nav_index[world_nav_index_count++] = i;
        }
    }
    world_hash_stage = "complete";
    return 1;
}
/* The hash over the indexed items, through find (the object lookup) and resolve (references to portable
 * keys). */
static int world_nav_hash_core(world_hash_find_fn find, void *map, world_nav_resolver resolve,
                               unsigned char out[32]) {
    world_nav_stage = "sha";
    if (!world_sha_nav &&
        (!world_sha_algorithm || BCryptCreateHash(world_sha_algorithm, &world_sha_nav, NULL, 0, NULL, 0,
                                                  BCRYPT_HASH_REUSABLE_FLAG) < 0)) {
        return 0;
    }
    world_nav_stage = "bank_phase";
    world_bank_phase banks;
    if (!world_banks_read(&banks)) {
        return 0;
    }
    uint64_t gone = 0, moved = 0;
    for (unsigned k = 0; k < world_nav_index_count; k++) {
        const world_hash_item *item = world_hash_item_at(world_nav_index[k]);
        unsigned char row[8 + 1 + 4 + WORLD_NAV_TIMING_BYTES + WORLD_NAV_MOTION_BYTES];
        unsigned length = 9;
        memcpy(row, &item->saved, 8);
        row[8] = 0;
        unsigned char *object = find(map, item->runtime, 4), *controller = NULL;
        uint64_t id = 0;
        uintptr_t vtable = 0;
        if (object) {
            world_nav_stage = "nav_object";
            if (!world_hash_reader(object + 8, &id, 8) || id != item->runtime ||
                !world_hash_reader(object + 0x200, &controller, 8)) {
                return 0;
            }
            row[8] = 1;
            if (controller && world_hash_reader(controller, &vtable, 8) &&
                pslot_canonical_vtable(vtable) == (uintptr_t)(X4P(0x2c51158))) {
                world_nav_snapshot captured;
                unsigned char raw[WORLD_NAV_RAW_BYTES];
                unsigned flags = 0;
                if (!world_nav_capture(world_hash_reader, resolve, (uintptr_t)image, (uintptr_t)object,
                                       (uintptr_t)controller, item->runtime, &captured, &world_nav_stage)) {
                    return 0;
                }
                world_nav_stage = "nav_phase_changed";
                if (captured.links.read != banks.read || captured.links.write != banks.write) {
                    return 0;
                }
                world_nav_encode(&captured, row + 13, row + 13 + WORLD_NAV_TIMING_BYTES, raw, &flags);
                row[8] = 2;
                memcpy(row + 9, &flags, 4);
                length = sizeof(row);
            } else {
                ++moved;
            }
        } else {
            ++gone;
        }
        if (BCryptHashData(world_sha_nav, row, length, 0) < 0) {
            world_nav_stage = "sha";
            return 0;
        }
    }
    if (BCryptFinishHash(world_sha_nav, out, 32, 0) < 0) {
        world_nav_stage = "sha";
        return 0;
    }
    world_nav_gone = gone;
    world_nav_moved = moved;
    world_nav_stage = "complete";
    return 1;
}
/* After a schema-2 capture, between captures: NAV_1:tick:count:sha256 into out. */
static int world_nav_hash(uint64_t tick, char *out, size_t capacity) {
    world_nav_stage = "no_capture";
    if (world_hash_schema != 2 || !world_hash_scans || world_hash_failures || tick <= world_hash_tick) {
        return 0;
    }
    world_nav_stage = "nav_layout_pins";
    if (!world_nav_layout_pins()) {
        return 0;
    }
    void *map = *(void **)(X4P(0x6cf1500));
    world_nav_stage = "map";
    if (!map) {
        return 0;
    }
    LARGE_INTEGER t0, t1, frequency;
    QueryPerformanceCounter(&t0);
    unsigned char raw[32];
    char hex[65];
    if (!world_nav_hash_core((world_hash_find_fn)(X4P(0xced70)), map, world_identity_portable, raw)) {
        return 0;
    }
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&frequency);
    world_nav_last_us = (uint64_t)((t1.QuadPart - t0.QuadPart) * 1000000 / frequency.QuadPart);
    if (world_nav_last_us > world_nav_max_us) {
        world_nav_max_us = world_nav_last_us;
    }
    ++world_nav_hashes;
    hex32(raw, hex);
    int n = snprintf(out, capacity, "NAV_1:%llu:%u:%s", (unsigned long long)tick, world_nav_index_count, hex);
    return n > 0 && (size_t)n < capacity;
}
static int world_nav_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity, "hashes=%llu index=%u gone=%llu moved=%llu last_us=%llu max_us=%llu stage=%s",
            (unsigned long long)world_nav_hashes, world_nav_index_count, (unsigned long long)world_nav_gone,
            (unsigned long long)world_nav_moved, (unsigned long long)world_nav_last_us,
            (unsigned long long)world_nav_max_us, world_nav_stage);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
