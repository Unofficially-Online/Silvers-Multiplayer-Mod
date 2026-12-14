/* Motion watch, part: dock door rows (native_gate_motion_watch_doors). Two clients' rows compare as per-door
 * sequences: the first that differs names whether a ship left the list, the deadline or an animation end
 * moved. */

/* A container's door test (in Container::Move and at an attention change) decides open or closed from the
 * door's state, its ships and a hold-open deadline. Its two calls go through stubs (the original runs once,
 * unchanged) that write a MOTION_DOOR row whenever a door's (state, result, ships, deadline) changed since
 * its last row. The door listener's two animation callbacks swap (CAS) to forwarders that write a row before
 * the original. Pins: the test, the listener's two slots, the two calls and the vtable entries. */
#define MOTION_DOOR_CHECK 0x4154f0u
#define MOTION_DOOR_SITES 2u
#define MOTION_DOOR_VTABLE 0x2c7ca08u /* U::Animation::DockDoorStateListener */
#define MOTION_DOOR_FINISHED 0x116eb10u /* slot 569 */
#define MOTION_DOOR_STARTED 0x116ea70u /* slot 570 */
#define MOTION_DOOR_RING 8192u
#define MOTION_DOOR_TABLE 1024u
static const unsigned motion_door_sites[MOTION_DOOR_SITES] = {
        0x41a62eu, 0x3f7c04u}; /* Container::Move, Container::vfunc701 */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, now, deadline;
    motion_ref_t door, ships[4];
    uint32_t site, state, count, result, kind, flag, ui;
} motion_door_row_t;
typedef struct {
    uint64_t door;
    uint32_t site;
    uint64_t last;
} motion_door_slot_t;
static motion_door_row_t *motion_door_ring;
static volatile LONG64 motion_door_rows;
static motion_door_slot_t motion_door_table[MOTION_DOOR_TABLE];
static SRWLOCK motion_door_lock = SRWLOCK_INIT;
static unsigned char *motion_door_stubs, motion_door_done[MOTION_DOOR_SITES];
static unsigned motion_door_swapped, motion_door_armed;
static uint64_t motion_door_checks, motion_door_full;
typedef unsigned char (*motion_door_check_fn)(void *, void *);
typedef void (*motion_door_listener_fn)(void *);
static uint64_t motion_door_now(void) {
    uint64_t now = 0;
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (tls && tls[0]) {
        read_local((unsigned char *)tls[0] + 0x300, &now, 8);
    }
    return now;
}
static motion_door_row_t *motion_door_begin(LONG64 *index_out) {
    if (!motion_door_ring) {
        return NULL;
    }
    LONG64 index = InterlockedIncrement64(&motion_door_rows) - 1;
    motion_door_row_t *r = &motion_door_ring[(uint64_t)index % MOTION_DOOR_RING];
    InterlockedExchange64(&r->ready, 0);
    memset((unsigned char *)r + sizeof(r->ready), 0, sizeof(*r) - sizeof(r->ready));
    r->tick = stats.issued;
    r->now = motion_door_now();
    r->ui = GetCurrentThreadId() == ui_thread;
    *index_out = index;
    for (unsigned i = 0; i < 4; i++) {
        r->ships[i] = motion_watch_ref(0);
    }
    return r;
}
/* A test's entry and result: a row when the door's state, result, ships or deadline changed since its last
 * row. */
static void motion_door_note(unsigned site, const unsigned char *entry, unsigned char result) {
    uint64_t door = 0, capacity = 0, count = 0, deadline = 0, ships[4] = {0};
    uint32_t state = 0;
    const unsigned char *list = NULL;
    ++motion_door_checks;
    if (!entry || !read_local(entry - 8, &door, 8) || !read_local(entry + 0x20, &capacity, 8) ||
        !read_local(entry + 0x28, &count, 8) || !read_local(entry + 0x30, &deadline, 8) ||
        !read_local(entry + 0x38, &state, 4)) {
        return;
    }
    if (capacity == 4) {
        list = entry;
    } else if (!read_local(entry, &list, 8)) {
        list = NULL;
    }
    for (unsigned i = 0; list && i < count && i < 4; i++) {
        if (!read_local(list + i * 8, &ships[i], 8)) {
            ships[i] = 0;
        }
    }
    uint64_t h = 1469598103934665603ULL;
    const uint64_t words[8] = {state, result, count, deadline, ships[0], ships[1], ships[2], ships[3]};
    for (unsigned i = 0; i < 8; i++) {
        h ^= words[i];
        h *= 1099511628211ULL;
    }
    h |= 1;
    AcquireSRWLockExclusive(&motion_door_lock);
    unsigned at = (unsigned)((door * 0x9e3779b97f4a7c15ULL) >> 54) % MOTION_DOOR_TABLE, probe = 0;
    int changed = 0;
    for (; probe < MOTION_DOOR_TABLE; probe++, at = (at + 1) % MOTION_DOOR_TABLE) {
        motion_door_slot_t *s = &motion_door_table[at];
        if (s->last && s->door == door && s->site == site) {
            changed = s->last != h;
            s->last = h;
            break;
        }
        if (!s->last) {
            s->door = door;
            s->site = site;
            s->last = h;
            changed = 1;
            break;
        }
    }
    if (probe == MOTION_DOOR_TABLE) {
        ++motion_door_full;
        changed = 1;
    }
    ReleaseSRWLockExclusive(&motion_door_lock);
    if (!changed) {
        return;
    }
    LONG64 index;
    motion_door_row_t *r = motion_door_begin(&index);
    if (!r) {
        return;
    }
    r->kind = 0;
    r->site = motion_door_sites[site];
    r->state = state;
    r->result = result;
    r->count = (uint32_t)(count > 0xffffffffULL ? 0xffffffffu : count);
    r->deadline = deadline;
    r->door = motion_watch_ref(door);
    for (unsigned i = 0; i < 4; i++) {
        r->ships[i] = motion_watch_ref(ships[i]);
    }
    InterlockedExchange64(&r->ready, index + 1);
}
static unsigned char motion_door_check0(void *a, void *entry) {
    unsigned char result = ((motion_door_check_fn)(void *)(X4P(MOTION_DOOR_CHECK)))(a, entry);
    motion_door_note(0, (const unsigned char *)entry, result);
    return result;
}
static unsigned char motion_door_check1(void *a, void *entry) {
    unsigned char result = ((motion_door_check_fn)(void *)(X4P(MOTION_DOOR_CHECK)))(a, entry);
    motion_door_note(1, (const unsigned char *)entry, result);
    return result;
}
/* The listener's animation callbacks: kind 1 started (slot 570), 2 finished (569; the original deletes the
 * listener). */
static void motion_door_listener_note(unsigned kind, const unsigned char *listener) {
    LONG64 index;
    motion_door_row_t *r = motion_door_begin(&index);
    uint64_t door = 0;
    unsigned char flag = 0;
    if (!r) {
        return;
    }
    r->kind = kind;
    if (listener && read_local(listener + 0x18, &door, 8)) {
        r->door = motion_watch_ref(door);
    }
    if (listener && read_local(listener + 0x28, &flag, 1)) {
        r->flag = flag;
    }
    InterlockedExchange64(&r->ready, index + 1);
}
static void motion_door_started(void *listener) {
    motion_door_listener_note(1, (const unsigned char *)listener);
    ((motion_door_listener_fn)(void *)(X4P(MOTION_DOOR_STARTED)))(listener);
}
static void motion_door_finished(void *listener) {
    motion_door_listener_note(2, (const unsigned char *)listener);
    ((motion_door_listener_fn)(void *)(X4P(MOTION_DOOR_FINISHED)))(listener);
}
static void *motion_door_target(unsigned i) {
    return i ? (void *)motion_door_check1 : (void *)motion_door_check0;
}
static unsigned char *motion_door_stub(unsigned i) {
    return motion_door_stubs + 0x20u * i;
}
static void *const motion_door_forwarders[2] = {(void *)motion_door_finished, (void *)motion_door_started};
static const unsigned motion_door_slots[2] = {569u, 570u},
                      motion_door_natives[2] = {MOTION_DOOR_FINISHED, MOTION_DOOR_STARTED};
/* 0 original, 1 ours, -1 anything else. */
static int motion_door_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(motion_door_sites[i]), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == motion_order_rel(motion_door_sites[i], X4P(MOTION_DOOR_CHECK))) {
        return 0;
    }
    if (motion_door_stubs && d == motion_order_rel(motion_door_sites[i], motion_door_stub(i))) {
        return 1;
    }
    return -1;
}
static int motion_door_pins(void) {
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        if (motion_door_state(i) < 0) {
            return 0;
        }
    }
    return hash_ok(X4P(MOTION_DOOR_CHECK), 0x16c,
                   "164bf9200e717d74a35c9b46bc6cc6d32ab785fdaf9f6f70d64b7ddef610d08e") &&
           hash_ok(X4P(MOTION_DOOR_STARTED), 0x14d,
                   "55fa984a390574b236272f9b5bf8baf9ac6c39f79ad5d0256cb2c04a9563dd3d");
}
static int motion_door_swap(unsigned i, void *expected, void *value) {
    unsigned char *p = X4P(MOTION_DOOR_VTABLE) + motion_door_slots[i] * 8u;
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int motion_door_owned(void) {
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        if (motion_door_done[i] && motion_door_state(i) != 1) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 2; i++) {
        if ((motion_door_swapped & (1u << i)) &&
            *(void **)(X4P(MOTION_DOOR_VTABLE) + motion_door_slots[i] * 8u) != motion_door_forwarders[i]) {
            return 0;
        }
    }
    return 1;
}
static void motion_door_restore(void) {
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        if (motion_door_done[i] && motion_door_state(i) == 1 &&
            motion_order_cas(motion_door_sites[i],
                             motion_order_rel(motion_door_sites[i], motion_door_stub(i)),
                             motion_order_rel(motion_door_sites[i], X4P(MOTION_DOOR_CHECK)))) {
            motion_door_done[i] = 0;
        }
    }
    for (unsigned i = 0; i < 2; i++) {
        if ((motion_door_swapped & (1u << i)) &&
            motion_door_swap(i, motion_door_forwarders[i], X4P(motion_door_natives[i]))) {
            motion_door_swapped &= ~(1u << i);
        }
    }
}
/* A stub page within rel32 reach of both calls. */
static unsigned char *motion_door_page(void) {
    uintptr_t at = (uintptr_t)(X4P(motion_door_sites[0])) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int fits = 1;
            for (unsigned i = 0; fits && i < MOTION_DOOR_SITES; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(motion_door_sites[i]) + 5);
                fits = d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000;
            }
            if (fits) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* Before the first admitted frame, on the MoveWorker; needs the motion watch (its references). */
static int motion_door_arm(void) {
    if (motion_door_armed) {
        return 1;
    }
    if (!motion_watch_armed || stats.issued || GetCurrentThreadId() != ui_thread || !motion_door_pins()) {
        return 0;
    }
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        if (motion_door_state(i) != 0) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 2; i++) {
        if (*(void **)(X4P(MOTION_DOOR_VTABLE) + motion_door_slots[i] * 8u) !=
            (void *)(X4P(motion_door_natives[i]))) {
            return 0;
        }
    }
    if (!motion_door_ring) {
        motion_door_ring = VirtualAlloc(NULL, sizeof(motion_door_row_t) * MOTION_DOOR_RING,
                                        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!motion_door_stubs) {
        motion_door_stubs = motion_door_page();
    }
    if (!motion_door_ring || !motion_door_stubs) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(motion_door_stubs, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *t = motion_door_target(i);
        memcpy(motion_door_stub(i), jump, 6);
        memcpy(motion_door_stub(i) + 6, &t, 8);
    }
    if (!VirtualProtect(motion_door_stubs, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), motion_door_stubs, 0x1000);
    for (unsigned i = 0; i < 2; i++) {
        if (!motion_door_swap(i, X4P(motion_door_natives[i]), motion_door_forwarders[i])) {
            motion_door_restore();
            return 0;
        }
        motion_door_swapped |= 1u << i;
    }
    for (unsigned i = 0; i < MOTION_DOOR_SITES; i++) {
        if (!motion_order_cas(motion_door_sites[i],
                              motion_order_rel(motion_door_sites[i], X4P(MOTION_DOOR_CHECK)),
                              motion_order_rel(motion_door_sites[i], motion_door_stub(i)))) {
            motion_door_restore();
            return 0;
        }
        motion_door_done[i] = 1;
    }
    motion_door_armed = 1;
    return 1;
}
static int motion_door_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_door_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_door_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_DOOR_RING && index < (uint64_t)(count - (LONG64)MOTION_DOOR_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const motion_door_row_t *r = &motion_door_ring[index % MOTION_DOOR_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0; /* still being written */
    }
    char door[48], ships[4][48];
    motion_ref_text(door, r->door);
    for (unsigned i = 0; i < 4; i++) {
        motion_ref_text(ships[i], r->ships[i]);
    }
    static const char *const kinds[3] = {"test", "started", "finished"};
    if (r->kind) {
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "door", door);
        status_text(&row, "kind", kinds[r->kind < 3 ? r->kind : 0]);
        status_uint(&row, "flag", r->flag);
        status_hex64(&row, "now", r->now);
        status_uint(&row, "ui", r->ui);
    } else {
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "door", door);
        status_text(&row, "kind", "test");
        status_hex_digits(&row, "site", r->site, 8);
        status_uint(&row, "state", r->state);
        status_uint(&row, "result", r->result);
        status_uint(&row, "count", r->count);
        status_key(&row, "ships");
        status_append_text(&row, ships[0]);
        status_append_text(&row, ",");
        status_append_text(&row, ships[1]);
        status_append_text(&row, ",");
        status_append_text(&row, ships[2]);
        status_append_text(&row, ",");
        status_append_text(&row, ships[3]);
        status_hex64(&row, "deadline", r->deadline);
        status_hex64(&row, "now", r->now);
        status_uint(&row, "ui", r->ui);
    }
    return status_end(&row);
}
