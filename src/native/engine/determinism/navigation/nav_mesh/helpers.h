/* Nav meshes, part. Cache work counts, failure, timing and the native thread block. */

/* The module failed: the next tick check stops the gate (186) with stage= why. Any thread. */
static int nmesh_fail(const char *why) {
    nmesh_stage = why;
    InterlockedIncrement64(&nmesh_failures);
    return 0;
}
/* FNV-1a over a value's eight bytes. */
static uint64_t nmesh_fnv(uint64_t hash, uint64_t value) {
    for (unsigned i = 0; i < 8; i++) {
        hash ^= (value >> (8 * i)) & 0xffu;
        hash *= 0x100000001b3ull;
    }
    return hash;
}
/* Microseconds between two counter readings, or since one. */
static uint64_t nmesh_us(LARGE_INTEGER from, LARGE_INTEGER to, LARGE_INTEGER frequency) {
    return frequency.QuadPart && to.QuadPart >= from.QuadPart
                   ? (uint64_t)((to.QuadPart - from.QuadPart) * 1000000 / frequency.QuadPart)
                   : 0;
}
static uint64_t nmesh_us_since(LARGE_INTEGER from) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return nmesh_us(from, now, frequency);
}
/* 'sync' and 'async' gate the cache's thread; 'observe' only writes rows. */
static int nmesh_gated_mode(void) {
    return nmesh_mode == NMESH_SYNC || nmesh_mode == NMESH_ASYNC;
}
/* The builder thread's TLS block (slot 0), made on demand as X4's own code makes it. */
static unsigned char *nmesh_tls_native(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0]) {
        return NULL;
    }
    unsigned char *block = slots[0];
    if (!block[X4_OFF_THREAD_STATE_INITIALIZED]) {
        ((void (*)(void))(void *)(X4P(NMESH_TLS_INIT)))();
        ++nmesh_tls_inits;
    }
    return block[X4_OFF_THREAD_STATE_INITIALIZED] ? block : NULL;
}
/* IDs waiting in the four sets and the rebuild list (-1 unreadable). */
static int64_t nmesh_pending(const unsigned char *cache) {
    uint64_t total = 0;
    for (unsigned i = 0; i < 5; i++) {
        uint64_t n = 0;
        if (!cache || !read_local(cache + nmesh_count_offsets[i], &n, 8)) {
            return -1;
        }
        total += n;
    }
    return (int64_t)total;
}
