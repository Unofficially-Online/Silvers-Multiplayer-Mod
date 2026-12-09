/* Join watch part: the watch's helpers. Included by session/join/join_watch.h only. */

/* ---- The watch's helpers (diagnostic) ---- */

/* The ID's place in the list (1-based; one already listed keeps its place: the probe's setup may run again),
 * 0 refused. */
static unsigned join_watch_add(uint64_t portable) {
    if (!portable) {
        return 0;
    }
    for (unsigned i = 0; i < join_watch.n; i++) {
        if (join_watch.portable[i] == portable) {
            return i + 1u;
        }
    }
    if (join_watch.n >= JOIN_WATCH_MAX) {
        return 0;
    }
    join_watch.portable[join_watch.n++] = portable;
    return join_watch.n;
}
static void join_watch_arm(uint64_t tick) {
    join_watch.tick = tick;
    join_watch.armed = join_watch.n != 0;
}
/* An engine object's predicate by vtable slot (const readers), -1 when it cannot be called. */
static int join_watch_call(unsigned char *object, uint32_t slot, int arg, int with_arg) {
#ifndef JOIN_OWN_PLATFORM
    uintptr_t vt = 0, fn = 0;
    if (!object || !join_read(object, &vt, 8) || !vt || !join_read((void *)(vt + slot), &fn, 8) ||
        fn < (uintptr_t)image || X4R(fn) >= JOIN_FLIGHT_IMAGE) {
        return -1;
    }
    return with_arg ? ((char (*)(void *, int))fn)(object, arg) != 0 : ((char (*)(void *))fn)(object) != 0;
#else
    (void)object;
    (void)slot;
    (void)arg;
    (void)with_arg;
    return -1;   /* the Linux gate: its own slots (not yet) */
#endif
}
/* A pointer that is a live object (its runtime ID resolves to it), else NULL. */
static unsigned char *join_watch_live(unsigned char *p) {
    uint64_t runtime = 0;
    return p && join_read(p + 8, &runtime, 8) && runtime && join_object(runtime) == p ? p : NULL;
}
static uint64_t join_watch_key(unsigned char *p) {
    uint64_t runtime = 0;
    unsigned klass;
    if (!p || !join_read(p + 8, &runtime, 8) || !runtime) {
        return 0;
    }
    uint64_t key = join_key(runtime, &klass);
    return key ? key : (runtime | (1ull << 62)); /* bit 62: a runtime ID without portable key */
}
static size_t join_watch_hex(char *out, size_t cap, const unsigned char *at, size_t n) {
    unsigned char b[64];
    size_t k = 0;
    if (n > sizeof(b) || !join_read(at, b, n)) {
        return (size_t)snprintf(out, cap, "-");
    }
    for (size_t i = 0; i < n && k + 3 < cap; i++) {
        k += (size_t)snprintf(out + k, cap - k, "%02x", b[i]);
    }
    return k;
}
static int join_watch_key_cmp(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}
/* The joiner's runtime ID of a watched portable: its own table's, else (an object its identity table leaves
 * out, a region) the session's runtime ID when that object exists here, since the load keeps saved IDs. */
static uint64_t join_watch_runtime(const join_tables *s, const join_tables *mine, uint64_t portable) {
    uint64_t r = join_runtime_of(mine, portable);
    if (r) {
        return r;
    }
    for (uint32_t k = 0; k < s->nids; k++) {
        if (s->ids[k].portable == portable) {
            return join_object(s->ids[k].runtime) ? s->ids[k].runtime : 0;
        }
    }
    return 0;
}
