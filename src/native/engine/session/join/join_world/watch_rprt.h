/* Join world part: RPRT, the watch's helpers, WATCHREFS and REFCOUNTS (diagnostic). Included by
 * session/join/join_world.h only. */

/* ---- RPRT (diagnostic) ---- */

/* JOIN_RPRT (native_gate_join_rprt with the watch): at a zone change X4 re-expresses a linear flight model's
 * plan through its vtable slot 7. The hook on that vtable entry (both sides, from the first watch dump)
 * records for a watched ship's model the tick, the matrix and the plan's position before and after, as
 * JOIN_RPRT rows in the watch dump. */
#define JOIN_RPRT_ENTRY 0x2c4f648u
#define JOIN_RPRT_FN 0xe84ea0u
#define JOIN_RPRT_ROWS 256u
typedef struct {
    uint64_t tick;
    uint32_t watched, thread;
    float m[16], before[4], after[4];
} join_rprt_row;
static join_rprt_row join_rprt_rows[JOIN_RPRT_ROWS];
static volatile LONG join_rprt_n;
static LONG join_rprt_shown;
static volatile LONG64 join_rprt_calls;
static int join_rprt_on, join_rprt_installed;
static void join_rprt_native(void *model, const float *m) {
    ((void (*)(void *, const float *))(void *)(X4P(JOIN_RPRT_FN)))(model, m);
}
static void (*join_rprt_original)(void *, const float *) = join_rprt_native; /* tests replace it */
static void join_rprt_hook(unsigned char *model, const float *m) {
    unsigned char *agent = NULL;
    int w = -1;
    float before[4] = {0, 0, 0, 0};
    InterlockedIncrement64(&join_rprt_calls);
    if (model && join_read(model + 0x10, &agent, 8) && agent) {
        for (unsigned i = 0; i < join_watch.n && i < JOIN_WATCH_MAX; i++) {
            if (join_watch.object[i] && join_nav_agent(join_watch.object[i]) == agent) {
                w = (int)i;
                break;
            }
        }
    }
    if (w >= 0) {
        (void)join_read(model + 0x70, before, 16);
    }
    join_rprt_original(model, m);
    if (w < 0) {
        return;
    }
    const LONG k = InterlockedIncrement(&join_rprt_n) - 1;
    if (k < 0 || (ULONG)k >= JOIN_RPRT_ROWS) {
        return;
    }
    join_rprt_row *r = &join_rprt_rows[k];
    r->tick = stats.issued;
    r->watched = (uint32_t)w;
    r->thread = GetCurrentThreadId();
    memcpy(r->m, m, sizeof(r->m));
    memcpy(r->before, before, 16);
    (void)join_read(model + 0x70, r->after, 16);
}
#ifndef JOIN_OWN_PLATFORM
static int join_rprt_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(JOIN_RPRT_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual =
            InterlockedCompareExchangePointer((void *volatile *)(X4P(JOIN_RPRT_ENTRY)), value, expected);
    VirtualProtect(X4P(JOIN_RPRT_ENTRY), 8, old, &ignored);
    return actual == expected;
}
static void join_rprt_install(void) {
    if (join_rprt_on && !join_rprt_installed && join_rprt_swap(X4P(JOIN_RPRT_FN), (void *)join_rprt_hook)) {
        join_rprt_installed = 1;
    }
}
static void join_rprt_restore(void) {
    if (join_rprt_installed && join_rprt_swap((void *)join_rprt_hook, X4P(JOIN_RPRT_FN))) {
        join_rprt_installed = 0;
    }
}
#else
static void join_rprt_install(void) {
}
static void join_rprt_restore(void) {
}
#endif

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
static int join_pcf_install(void); /* session/join/join.h: JOIN_WATCHPCF's call sites */
static unsigned join_pcf_mask;

/* ---- WATCHREFS and REFCOUNTS (diagnostic) ---- */

/* JOIN_WATCHREFS (the first dump after T+1 only): who points at a watched object. Scans the process's
 * committed private read-write memory for the object's address and lists each hit: the holder (the nearest
 * image pointer within 0x400 bytes before the hit, taken as its vtable: RVA, offset, key when it is a
 * component) and the 16 bytes after the hit. At most 64 hits. */
#define JOIN_REFS_HITS 64u
#define JOIN_REFS_BACK 0x400u
static size_t join_watch_refs(char *out, size_t cap, char side, uint64_t tick, uint64_t portable,
                              const unsigned char *object) {
#ifdef JOIN_OWN_PLATFORM
    (void)out;
    (void)cap;
    (void)side;
    (void)tick;
    (void)portable;
    (void)object;
    return 0; /* the Linux gate: no VirtualQuery walk (not yet) */
#else
    static uintptr_t chunk[8192];
    size_t at = 0;
    unsigned hits = 0;
    uint64_t scanned = 0;
    MEMORY_BASIC_INFORMATION mbi;
    const unsigned char *p = NULL;
    const uintptr_t want = (uintptr_t)object, lo = (uintptr_t)image, hi = (uintptr_t)X4P(JOIN_FLIGHT_IMAGE);
    while (hits < JOIN_REFS_HITS && VirtualQuery(p, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const unsigned char *base = (const unsigned char *)mbi.BaseAddress, *end = base + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
            (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)) &&
            base != (const unsigned char *)chunk) {
            for (const unsigned char *c = base; c < end && hits < JOIN_REFS_HITS; c += sizeof(chunk)) {
                const size_t n = (size_t)(end - c) < sizeof(chunk) ? (size_t)(end - c) : sizeof(chunk);
                if ((const unsigned char *)chunk >= c && (const unsigned char *)chunk < c + n) {
                    continue;   /* our own buffer */
                }
                if (!join_read(c, chunk, n)) {
                    continue;
                }
                scanned += n;
                for (size_t k = 0; k < n / 8u && hits < JOIN_REFS_HITS; k++) {
                    if (chunk[k] != want) {
                        continue;
                    }
                    const unsigned char *hit = c + 8u * k;
                    uintptr_t holder = 0, vt = 0, after[2] = {0, 0};
                    for (uintptr_t b = 8u; b <= JOIN_REFS_BACK; b += 8u) {
                        uintptr_t w = 0;
                        if ((uintptr_t)hit < b || !join_read(hit - b, &w, 8)) {
                            break;
                        }
                        if (w >= lo && w < hi) {
                            holder = (uintptr_t)(hit - b);
                            vt = w;
                            break;
                        }
                    }
                    (void)join_read(hit + 8, after, 16);
                    ++hits;
                    if (at + 200u < cap) {
                        at += (size_t)snprintf(
                                out + at, cap - at,
                                "[X4LAN] NATIVE_GATE JOIN_WATCHREFS side=%c tick=%llu id=%llx hit=%u addr=%llx holder=%x+%x key=%llx after=%llx,%llx ctx=",
                                side, (unsigned long long)tick, (unsigned long long)portable, hits,
                                (unsigned long long)(uintptr_t)hit, vt ? (unsigned)(X4R(vt)) : 0u,
                                holder ? (unsigned)((uintptr_t)hit - holder) : 0u,
                                (unsigned long long)(holder ? join_watch_key((unsigned char *)holder) : 0u),
                                (unsigned long long)after[0], (unsigned long long)after[1]);
                    }
                    /* ctx: 0x40 bytes before the hit and 0x40 from it, as qwords (image pointers as i+RVA) */
                    for (int q = -8; q < 8 && at + 24u < cap; q++) {
                        uintptr_t w = 0;
                        (void)join_read(hit + 8 * q, &w, 8);
                        if (w >= lo && w < hi) {
                            at += (size_t)snprintf(out + at, cap - at, "%si+%x", q == -8 ? "" : ",",
                                                   (unsigned)(X4R(w)));
                        } else {
                            at += (size_t)snprintf(out + at, cap - at, "%s%llx", q == -8 ? "" : ",",
                                                   (unsigned long long)w);
                        }
                    }
                    if (at + 3u < cap) {
                        at += (size_t)snprintf(out + at, cap - at, "\r\n");
                    }
                }
            }
        }
        if (end <= p) {
            break;
        }
        p = end;
    }
    uint32_t count = 0;
    (void)join_read(object + 0x40, &count, 4);
    if (at + 160u < cap) {
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_WATCHREFS side=%c tick=%llu id=%llx hits=%u count=%u scanned=%llu\r\n",
                side, (unsigned long long)tick, (unsigned long long)portable, hits, count,
                (unsigned long long)scanned);
    }
    return at;
#endif
}
/* JOIN_REFCOUNTS (with the watch, after T+1): the reference count of every ship and docking bay of the
 * census, by portable ID (JOIN_REFCOUNT rows): how many objects a load leaves with another count than the
 * session's. */
static void join_refcounts_dump(uint64_t tick) {
    static const uint32_t types[] = {0x2b7d738u, 0x2b7feb8u, 0x2b82440u,
                                     0x2b9bff8u, 0x2b99a88u, 0x2ad9ca0u}; /* ShipXS/S/M/L/XL, DockingBay */
    const size_t cap = 1u << 16;
    char *out = malloc(cap);
    size_t at = 0;
    if (!out) {
        return;
    }
    const unsigned total = world_hash_count + world_hash_created_count;
    unsigned shown = 0;
    for (unsigned i = 0; i < total; i++) {
        const world_hash_item *item = world_hash_item_at(i);
        unsigned char *o = item->runtime ? join_object(item->runtime) : NULL;
        uintptr_t vt = 0;
        uint32_t count = 0;
        if (!o || !join_read(o, &vt, 8) || vt < (uintptr_t)image || !join_read(o + 0x40, &count, 4)) {
            continue;
        }
        const uint32_t rva = (uint32_t)(X4R(vt));
        int want = 0;
        for (unsigned k = 0; k < sizeof(types) / sizeof(types[0]); k++) {
            want |= rva == types[k];
        }
        if (!want) {
            continue;
        }
        if (at + 96u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
        at += (size_t)snprintf(out + at, cap - at,
                               "[X4LAN] NATIVE_GATE JOIN_REFCOUNT tick=%llu id=%llx type=%x count=%u\r\n",
                               (unsigned long long)tick, (unsigned long long)item->saved, rva, count);
        ++shown;
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_REFCOUNT tick=%llu shown=%u total=%u\r\n",
                           (unsigned long long)tick, shown, total);
    crash_note_write(out, (int)at);
    free(out);
}
