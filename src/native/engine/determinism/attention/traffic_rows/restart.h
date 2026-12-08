/* Traffic rows, part: a join's traffic restart and the ready check. */

/* ---- A join's traffic restart ---- */

/* At the join's tick (session/join/join.h join_shape_reset sets tp_rebuild_tick on every client) every active
 * traffic object gets X4's own restart byte, so the next pass rebuilds them all alike. Status
 * rebuild=tick:objects:networks. */
static volatile LONG64 tp_rebuild_tick, tp_rebuilt, tp_rebuild_networks;
/* The same tick puts every object's camera step back to its first (-1.0), so the steps fall on the same
 * ticks. */
#define TP_CAMERA_STEP 0x248u
/* The session's active traffic objects for a joiner's restart: every client notes, per network, its zone's
 * portable key, the object count and which are on; the saver's notes travel in the join package, and the
 * joiner switches on (X4's switch-on, retried while its waypoint caches fill) and marks what the session had
 * on. Status active=notes:rx:switched:extra:mismatch:built:unbuilt:tries:wait_ms. */
/* X4's switch-off of a whole network (Zone::Move 0x834cc7, MassTrafficUpdateTask) */
#define TP_NETWORK_OFF 0x82f110u
typedef void (*tp_network_off_fn)(void *);
static tp_network_off_fn tp_network_off_native; /* tests only */
static volatile LONG64 tp_quiet_checks, tp_quiet_offs;
#define TP_SWITCH_ON 0x8aacb0u
typedef void (*tp_switch_on_fn)(void *);
static tp_switch_on_fn tp_switch_on_native; /* tests only */
/* One try: the octrees are there at the restart (determinism/navigation/nav_octree.h noct_join_native). */
static unsigned tp_switch_wait_ms = 0u;
static volatile LONG64 tp_active_built, tp_active_unbuilt, tp_active_tries, tp_active_wait_ms;
static int tp_switch_on_now(unsigned char *object) {
    const tp_switch_on_fn on =
            tp_switch_on_native ? tp_switch_on_native : (tp_switch_on_fn)(void *)(X4P(TP_SWITCH_ON));
    const ULONGLONG start = GetTickCount64();
    unsigned char now = 0;
    for (;;) {
        on(object);
        InterlockedIncrement64(&tp_active_tries);
        if (read_local(object + 0x1d0, &now, 1) && now) {
            break;
        }
        if (GetTickCount64() - start >= tp_switch_wait_ms) {
            break;
        }
        Sleep(2);
    }
    InterlockedAdd64(&tp_active_wait_ms, (LONG64)(GetTickCount64() - start));
    return now != 0;
}
#define TP_ACTIVE_SLOTS 2048u
#define TP_ACTIVE_RX 1024u
typedef struct {
    uintptr_t network;
    uint64_t zone, mask;
    uint32_t count, used;
} tp_active_note;
typedef struct {
    uint64_t zone, mask;
    uint32_t count;
} tp_active_rec;
static tp_active_note tp_active_notes[TP_ACTIVE_SLOTS];
static tp_active_rec tp_active_rx[TP_ACTIVE_RX];
static unsigned tp_active_nrx, tp_active_nnotes;
static SRWLOCK tp_active_lock = SRWLOCK_INIT;
static volatile LONG64 tp_active_switched, tp_active_extra, tp_active_mismatch, tp_active_full;
static uint64_t (*tp_zone_key_test)(void *zone); /* tests: a zone's portable key without world identities */
static uint64_t tp_zone_key(void *zone) {
    uint64_t runtime = 0;
    unsigned klass = 0;
    if (tp_zone_key_test) {
        return tp_zone_key_test(zone);
    }
    if (!zone || !read_local((unsigned char *)zone + 8, &runtime, 8) || !runtime) {
        return 0;
    }
    return world_identity_key(runtime, &klass);
}
static void tp_active_note_network(unsigned char *network, void *zone) {
    unsigned char *objects[128];
    const unsigned n = tq_objects(network, objects, 128);
    uint64_t mask = 0;
    for (unsigned i = 0; i < n && i < 64; i++) {
        unsigned char on = 0;
        if (read_local(objects[i] + 0x1d0, &on, 1) && on) {
            mask |= 1ull << i;
        }
    }
    const uintptr_t key = (uintptr_t)network;
    unsigned slot = (unsigned)((key >> 4) * 0x9e3779b1u) % TP_ACTIVE_SLOTS;
    AcquireSRWLockExclusive(&tp_active_lock);
    for (unsigned probe = 0; probe < TP_ACTIVE_SLOTS; probe++, slot = (slot + 1) % TP_ACTIVE_SLOTS) {
        tp_active_note *e = &tp_active_notes[slot];
        if (e->used && e->network != key) {
            continue;
        }
        if (!e->used) {
            e->used = 1;
            e->network = key;
            ++tp_active_nnotes;
        }
        e->zone = tp_zone_key(zone);
        e->count = n > 64 ? UINT32_MAX : n;
        e->mask = mask;
        ReleaseSRWLockExclusive(&tp_active_lock);
        return;
    }
    ReleaseSRWLockExclusive(&tp_active_lock);
    InterlockedIncrement64(&tp_active_full);
}
/* built: switched on here by 0x8aacb0; unbuilt: its build still failed at the time cap, the object off. */
/* gate.traffic_active_state(): "v1|zone:count:mask;..." (hex) for the networks with an object on and a portable
 * zone, or "v1|-". A wire format: keep it byte-identical. */
static int tp_active_state(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "v1|");
    unsigned rows = 0;
    AcquireSRWLockShared(&tp_active_lock);
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < TP_ACTIVE_SLOTS; i++) {
        const tp_active_note *e = &tp_active_notes[i];
        if (!e->used || !e->mask || !e->zone || e->count == UINT32_MAX) {
            continue;
        }
        n += snprintf(out + n, capacity - (size_t)n, "%s%llx:%x:%llx", rows ? ";" : "",
                      (unsigned long long)e->zone, e->count, (unsigned long long)e->mask);
        ++rows;
    }
    ReleaseSRWLockShared(&tp_active_lock);
    if (n > 0 && (size_t)n < capacity && !rows) {
        n += snprintf(out + n, capacity - (size_t)n, "-");
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static int tp_active_restore(const char *text) {
    if (!text || strncmp(text, "v1|", 3)) {
        return 0;
    }
    const char *p = text + 3;
    unsigned m = 0;
    if (!strcmp(p, "-")) {
        tp_active_nrx = 0;
        return 1;
    }
    while (*p) {
        unsigned long long zone = 0, mask = 0;
        unsigned count = 0;
        int used = 0;
        if (m >= TP_ACTIVE_RX || sscanf(p, "%llx:%x:%llx%n", &zone, &count, &mask, &used) != 3 || !zone ||
            !mask || count > 64) {
            return 0;
        }
        tp_active_rx[m].zone = zone;
        tp_active_rx[m].count = count;
        tp_active_rx[m].mask = mask;
        ++m;
        p += used;
        if (*p == ';') {
            ++p;
        } else if (*p) {
            return 0;
        }
    }
    tp_active_nrx = m;
    return 1;
}
static void tp_rebuild_mark(unsigned char *network, void *zone) {
    unsigned char *objects[128];
    const unsigned n = tq_objects(network, objects, 128);
    unsigned any = 0;
    const tp_active_rec *want = NULL;
    if (tp_active_nrx) {
        const uint64_t key = tp_zone_key(zone);
        for (unsigned i = 0; key && i < tp_active_nrx; i++) {
            if (tp_active_rx[i].zone == key) {
                want = &tp_active_rx[i];
                break;
            }
        }
        if (want && want->count != n) {
            InterlockedIncrement64(&tp_active_mismatch);
            want = NULL;
        }
    }
    for (unsigned i = 0; i < n; i++) {
        unsigned char on = 0;
        const double first = -1.0;
        memcpy(objects[i] + TP_CAMERA_STEP, &first, 8);
        const int here = read_local(objects[i] + 0x1d0, &on, 1) && on,
                  there = want && i < 64 && (want->mask >> i & 1ull);
        if (there && !here) {
            InterlockedIncrement64(tp_switch_on_now(objects[i]) ? &tp_active_built : &tp_active_unbuilt);
            if (!tp_watch_network || tp_watch_network == network) {
                tp_watch_network = network;
                if (tp_watch_nobjects < TP_WATCH_OBJECTS) {
                    tp_watch_objects[tp_watch_nobjects++] = objects[i];
                }
                mt_join_watch = tp_watch_join;
                tp_watch_note(1, 0);
            }
        }
        if (here || there) {
            *(volatile unsigned char *)(objects[i] + 0x28c) = 1;
            InterlockedIncrement64(&tp_rebuilt);
            any = 1;
        }
        if (there && !here) {
            InterlockedIncrement64(&tp_active_switched);
        }
        if (here && want && !there) {
            InterlockedIncrement64(&tp_active_extra);
        }
    }
    if (any) {
        InterlockedIncrement64(&tp_rebuild_networks);
    }
}

/* ---- The ready check ---- */

/* 0x834ca9: every Zone::Move of a zone with a network; growth since the last count is from outside
 * Zone::Move; then the native check and, when it passes, the pass. */
static char tq_check(void *network, void *zone) {
    InterlockedIncrement64(&rc_stub_calls[TQ_CHECK_CALL]);
    {
        const LONG64 at = InterlockedCompareExchange64(&tp_rebuild_tick, 0, 0);
        if (at && stats.issued == (uint64_t)at) {
            tp_rebuild_mark(network, zone);
        }
    }
    /* This update's objects on, for a saver's package (tp_active_state). */
    tp_active_note_network(network, zone);
    tq_note(network, 0x10du, &tq_outside_count);
    const int watched = tp_watch_network && network == tp_watch_network;
    if (watched) {
        tp_watch_note(2, 0);
    }
    /* A join's quiet window (determinism/physics/mass_traffic.h mt_quiet_at): off, and no pass. */
    if (mt_quiet(stats.issued)) {
        InterlockedIncrement64(&tp_quiet_checks);
        unsigned char *objects[128];
        const unsigned n = tq_objects(network, objects, 128);
        int any = 0;
        for (unsigned i = 0; i < n && !any; i++) {
            unsigned char on = 0;
            any = read_local(objects[i] + 0x1d0, &on, 1) && on;
        }
        if (any) {
            (tp_network_off_native ? tp_network_off_native
                                   : (tp_network_off_fn)(void *)(X4P(TP_NETWORK_OFF)))(network);
            InterlockedIncrement64(&tp_quiet_offs);
        }
        return 0;
    }
    const char ready =
            (tq_check_native ? tq_check_native
                             : (tq_check_fn)(void *)(X4P(rc_calls[TQ_CHECK_CALL].target)))(network);
    if (watched) {
        InterlockedIncrement64(&tp_watch_checks);
        if (ready) {
            InterlockedIncrement64(&tp_watch_ready);
        }
        tp_watch_note(3, (uint8_t)ready);
    }
    if (ready && (rc_installed_groups & (1u << RC_TRAFFIC_PASS))) {
        tp_pass(network, zone);
    }
    return ready;
}
