/* World census part: the nav-only hash's text and status between captures. Included by session/world_hash.h
 * only. */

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
