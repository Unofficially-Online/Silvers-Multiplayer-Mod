/* Motion watch, part: order, refresh, target and event rows (native_gate_motion_watch_orders), and their
 * arming. Rows written off the MoveWorker publish through a per-row ready word: one not yet complete reads as
 * absent. */

/* ---- Order rows ---- */

/* AI move actions queue a FlightPoint for the agent through four calls of X4's AddTargetPointToPathOrders.
 * The four calls go through stubs that record a watched ship's point (reference mapped, connection pointer as
 * a flag) and two return addresses, then queue it unchanged. A point that already differs names the AI-side
 * computation; one that agrees moves the search into the pathing. Pins: the four creators and the queue. */
#define MOTION_ORDER_SITES 4u
#define MOTION_ORDER_QUEUE 0xeadf30u
#define MOTION_ORDER_RING 4096u
static const unsigned motion_order_sites[MOTION_ORDER_SITES] = {0x6e0962u, 0x6e0ae9u, 0x6e0c72u, 0x6e0df9u};
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, saved;
    uint32_t site, chain[2], connection;
    motion_ref_t ref;
    unsigned char point[0x50];
} motion_order_row_t;
static motion_order_row_t *motion_order_ring;
static volatile LONG64 motion_order_rows;
static unsigned char *motion_order_stubs;
static unsigned char motion_order_done[MOTION_ORDER_SITES];
static int motion_order_installed;
typedef void *(*motion_order_fn)(void *, uint64_t, void *, uint64_t);
static int32_t motion_order_rel(unsigned site, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(site) + 5));
}
static void motion_order_note(unsigned site, uint64_t runtime, const unsigned char *point) {
    unsigned klass;
    uint64_t key = runtime ? world_identity_key(runtime, &klass) : 0;
    unsigned i = 0;
    for (; i < motion_watch_count; i++) {
        if (motion_watch_saved[i] == key) {
            break;
        }
    }
    if (!key || i == motion_watch_count || !motion_order_ring) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&motion_order_rows) - 1;
    motion_order_row_t *r = &motion_order_ring[(uint64_t)index % MOTION_ORDER_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->saved = key;
    r->site = motion_order_sites[site];
    r->connection = 0;
    memset(&r->ref, 0, sizeof(r->ref));
    motion_chain(0, r->chain, 2);
    if (!point || !read_local(point + 0x10, r->point, 0x50)) {
        memset(r->point, 0, sizeof(r->point));
        r->site |= 0x80000000u;
    } else {
        uint64_t ref, connection;
        memcpy(&ref, r->point, 8);
        memcpy(&connection, r->point + 8, 8);
        r->ref = motion_watch_ref(ref);
        r->connection = connection != 0;
        memset(r->point, 0, 16);
    }
    InterlockedExchange64(&r->ready, index + 1);
}
#define MOTION_ORDER_STUB(i)                                                            \
    static void *motion_order_stub##i(void *m, uint64_t id, void *point, uint64_t a4) { \
        motion_order_note(i, id, point);                                                \
        return ((motion_order_fn)(void *)(X4P(MOTION_ORDER_QUEUE)))(m, id, point, a4);  \
    }
MOTION_ORDER_STUB(0)
MOTION_ORDER_STUB(1)
MOTION_ORDER_STUB(2)
MOTION_ORDER_STUB(3)
static void *motion_order_targets(unsigned i) {
    void *t[MOTION_ORDER_SITES] = {(void *)motion_order_stub0, (void *)motion_order_stub1,
                                   (void *)motion_order_stub2, (void *)motion_order_stub3};
    return t[i];
}
/* 0 original, 1 ours, -1 anything else. */
static int motion_order_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(motion_order_sites[i]), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == motion_order_rel(motion_order_sites[i], X4P(MOTION_ORDER_QUEUE))) {
        return 0;
    }
    if (motion_order_stubs && d == motion_order_rel(motion_order_sites[i], motion_order_stubs + 0x20u * i)) {
        return 1;
    }
    return -1;
}
static int motion_order_pins(void) {
    static unsigned char copy[0x620];
    if (!read_local(X4P(0x6e0810), copy, 0x620)) {
        return 0;
    }
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        if (motion_order_state(i) < 0) {
            return 0;
        }
        int32_t d = motion_order_rel(motion_order_sites[i], X4P(MOTION_ORDER_QUEUE));
        memcpy(copy + (motion_order_sites[i] - 0x6e0810u) + 1, &d, 4);
    }
    return hash_ok(copy, 0x620, "15ef878ad087578283c4beabb46ff411756f350beb9864d6097f72f9c6575997") &&
           hash_ok(X4P(MOTION_ORDER_QUEUE), 0x8e,
                   "5b340dfed542b9b2deed1aee352bfe20627adebd7d33ab4a8d1bd45c684d30c7");
}

/* ---- Refresh rows ---- */

/* The calls of X4's flight parameter refresh (controller, slot, flag) that no other module pins: in one
 * caller, in OnUpdateEngineParameters (the periodic one) and in NavigationController slot 36. The others are
 * left alone: other modules hash the code around them every tick or at a capture. */
#define MOTION_REFRESH_SITES 3u
#define MOTION_REFRESH_FN 0xea1e80u
#define MOTION_REFRESH_RING 4096u
#define MOTION_REFRESH_STUBS 0x200u /* offset of the refresh stubs on the stub page */
static const unsigned motion_refresh_sites[MOTION_REFRESH_SITES] = {0xd8dddeu, 0xea1d9au, 0xea94acu};
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, saved;
    uint32_t site, flag, slot, ui, chain[4];
    unsigned char before[16], after[16];
} motion_refresh_row_t;
static motion_refresh_row_t *motion_refresh_ring;
static volatile LONG64 motion_refresh_rows;
static unsigned char motion_refresh_done[MOTION_REFRESH_SITES];
typedef uint64_t (*motion_refresh_fn)(void *, void *, uint64_t);
/* The watched index of a controller's ship, or -1 (no reads beyond the controller's ship and its ID). */
static int motion_refresh_watched(const unsigned char *nav) {
    unsigned char *ship = NULL;
    uint64_t id = 0;
    if (!nav || !read_local(nav + 0x28, &ship, 8) || !ship || !read_local(ship + 8, &id, 8) || !id) {
        return -1;
    }
    for (unsigned i = 0; i < motion_watch_count; i++) {
        if (motion_watch_runtime[i] == id) {
            return (int)i;
        }
    }
    return -1;
}
static uint64_t motion_refresh_call(unsigned site, void *nav, void *slot, uint64_t flag) {
    motion_refresh_fn original = (motion_refresh_fn)(void *)(X4P(MOTION_REFRESH_FN));
    int w = motion_refresh_ring ? motion_refresh_watched(nav) : -1;
    if (w < 0) {
        return original(nav, slot, flag);
    }
    unsigned char before[16] = {0};
    motion_fp_fields(slot, before);
    uint64_t result = original(nav, slot, flag);
    LONG64 index = InterlockedIncrement64(&motion_refresh_rows) - 1;
    motion_refresh_row_t *r = &motion_refresh_ring[(uint64_t)index % MOTION_REFRESH_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->saved = motion_watch_saved[w];
    r->site = motion_refresh_sites[site];
    r->flag = (uint32_t)(flag & 0xff);
    r->ui = GetCurrentThreadId() == ui_thread;
    memcpy(r->before, before, 16);
    memset(r->after, 0, 16);
    motion_fp_fields(slot, r->after);
    /* Which slot: 0 the read slot (index), 1 the written slot (index2), 2 the third copy, 3 other. */
    unsigned char *agent = NULL;
    uint32_t i1 = 0, i2 = 0;
    r->slot = 3;
    if (read_local((unsigned char *)nav + 0x40, &agent, 8) && agent &&
        read_local(X4P(MOTION_WATCH_INDEX), &i1, 4) && read_local(X4P(MOTION_PATHING_INDEX2), &i2, 4)) {
        r->slot = (unsigned char *)slot == agent + (size_t)i1 * 0x1a0u   ? 0u
                  : (unsigned char *)slot == agent + (size_t)i2 * 0x1a0u ? 1u
                  : (unsigned char *)slot == agent + 0x340               ? 2u
                                                                         : 3u;
    }
    motion_chain(0, r->chain, 4);
    InterlockedExchange64(&r->ready, index + 1);
    return result;
}
#define MOTION_REFRESH_STUB(i)                                                     \
    static uint64_t motion_refresh_stub##i(void *nav, void *slot, uint64_t flag) { \
        return motion_refresh_call(i, nav, slot, flag);                            \
    }
MOTION_REFRESH_STUB(0)
MOTION_REFRESH_STUB(1)
MOTION_REFRESH_STUB(2)
static void *motion_refresh_target(unsigned i) {
    void *t[MOTION_REFRESH_SITES] = {(void *)motion_refresh_stub0, (void *)motion_refresh_stub1,
                                     (void *)motion_refresh_stub2};
    return t[i];
}
static unsigned char *motion_refresh_stub(unsigned i);
/* 0 original, 1 ours, -1 anything else. */
static int motion_refresh_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(motion_refresh_sites[i]), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == motion_order_rel(motion_refresh_sites[i], X4P(MOTION_REFRESH_FN))) {
        return 0;
    }
    if (motion_order_stubs && d == motion_order_rel(motion_refresh_sites[i], motion_refresh_stub(i))) {
        return 1;
    }
    return -1;
}
static int motion_refresh_pins(void) {
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        if (motion_refresh_state(i) < 0) {
            return 0;
        }
    }
    return hash_ok(X4P(MOTION_REFRESH_FN), 0x180,
                   "f6f2e15839d1ef5ae54f0b72970bf8b07d656dc984a4dcbaf8529edcf66eb3ca");
}
static int motion_refresh_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_refresh_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_refresh_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_REFRESH_RING && index < (uint64_t)(count - (LONG64)MOTION_REFRESH_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const motion_refresh_row_t *r = &motion_refresh_ring[index % MOTION_REFRESH_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0; /* still being written */
    }
    static const char *const slots[4] = {"read", "written", "third", "other"};
    char before[33], after[33];
    motion_watch_hex(before, r->before, 16);
    motion_watch_hex(after, r->after, 16);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_hex_digits(&row, "site", r->site, 8);
    status_uint(&row, "flag", r->flag);
    status_text(&row, "slot", slots[r->slot & 3u]);
    status_uint(&row, "ui", r->ui);
    status_key(&row, "chain");
    status_append_hex_digits(&row, r->chain[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[2], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[3], 8);
    status_text(&row, "before", before);
    status_text(&row, "after", after);
    return status_end(&row);
}
static unsigned char *motion_order_page(void) {
    uintptr_t at = (uintptr_t)(X4P(motion_order_sites[0])) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int fits = 1;
            for (unsigned i = 0; fits && i < MOTION_ORDER_SITES; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(motion_order_sites[i]) + 5);
                fits = d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000;
            }
            for (unsigned i = 0; fits && i < MOTION_REFRESH_SITES; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(motion_refresh_sites[i]) + 5);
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
static int motion_order_cas(unsigned site, int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(site + 1, e, v, 4);
}
static unsigned char *motion_refresh_stub(unsigned i) {
    return motion_order_stubs + MOTION_REFRESH_STUBS + 0x20u * i;
}

/* ---- Target rows ---- */

/* Who sets a watched ship's flight model target. Spline, Linear, Forced and MassTraffic keep the base
 * FlightControlModel::SetTarget in vtable slot 3; the four entries swap (CAS) to a forwarder. When the
 * model's agent (+0x10) is one the watch read last frame (pointer compare, no reads for other ships), it
 * records the transform and reference as passed, the flag and four return addresses (SetTarget's caller
 * first), then calls SetTarget unchanged. Pinned: SetTarget's bytes. */
#define MOTION_TARGET_SET 0xeaf620u
#define MOTION_TARGET_ENTRIES 4u
#define MOTION_TARGET_RING 4096u
static const unsigned motion_target_entries[MOTION_TARGET_ENTRIES] = {0x2c4f480u + 0x18u, 0x2c4f610u + 0x18u,
                                                                      0x2c4f7d0u + 0x18u, 0x2c4f8d0u + 0x18u};
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, saved;
    uint32_t model_vt, flag, chain[4];
    motion_ref_t ref;
    unsigned char transform[0x40];
} motion_target_row_t;
static motion_target_row_t *motion_target_ring;
static volatile LONG64 motion_target_rows;
static unsigned motion_target_swapped;
typedef void (*motion_target_fn)(void *, const void *, uint64_t, void *);
static void motion_target_note(void *model, const void *transform, uint64_t ref, void *flag) {
    if (!motion_target_ring || !model) {
        return;
    }
    void *agent = *(void *const *)((const unsigned char *)model + 0x10);
    unsigned i = 0;
    if (!agent) {
        return;
    }
    for (; i < motion_watch_count; i++) {
        if (motion_watch_agent[i] == agent) {
            break;
        }
    }
    if (i == motion_watch_count) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&motion_target_rows) - 1;
    motion_target_row_t *r = &motion_target_ring[(uint64_t)index % MOTION_TARGET_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->saved = motion_watch_saved[i];
    r->model_vt = motion_watch_rva(*(void *const *)model);
    r->flag = flag != NULL;
    motion_chain(0, r->chain, 4);
    if (!transform || !read_local(transform, r->transform, 0x40)) {
        memset(r->transform, 0, sizeof(r->transform));
        r->flag |= 0x80000000u;
    }
    r->ref = motion_watch_ref(ref);
    InterlockedExchange64(&r->ready, index + 1);
}
static void motion_target_set(void *model, const void *transform, uint64_t ref, void *flag) {
    motion_target_note(model, transform, ref, flag);
    ((motion_target_fn)(void *)(X4P(MOTION_TARGET_SET)))(model, transform, ref, flag);
}

/* ---- Event rows ---- */

/* The boost and travel mode events of watched ships.
 * Each event class's Dispatch (vtable slot 2: event, target, sender, time)
 * swaps (CAS) to a forwarder that, when the target is a watched ship (its
 * runtime ID compared with the watch's), records the event, its time, the
 * thread's game time (TLS+0x300), the event's +0x18 word, whether it runs on
 * the MoveWorker and four image return addresses, then dispatches unchanged.
 * Pinned: each Dispatch body. */
#define MOTION_EVENT_KINDS 8u
#define MOTION_EVENT_RING 4096u
static const struct {
    unsigned vtable, dispatch, size;
    const char *name, *sha;
} motion_event_kinds[MOTION_EVENT_KINDS] = {
        {0x2bafc38u, 0x973f20u, 0x13u, "start_travel",
         "ec6d50b804743fd42684341bd026323727faa71fffced56085d40cde581879d1"},
        {0x2bab068u, 0x9a4aa0u, 0x1bu, "stop_travel",
         "63f8e387378562ddcd9439d42e22eeca12e4e7388ea5bfcec3a2451c337c1d83"},
        {0x2baaf50u, 0x9a4ae0u, 0x1bu, "charge_started",
         "a2f3aca8d0e34b5e5f7a66bccf461e6cbf243b37ca0a1d8a437c43c506ff47e5"},
        {0x2b48e40u, 0x69e650u, 0x13u, "travel_started",
         "91c946c11b2afb372fae2b54b54e7b8aac4e0885c9a39bdc7389dcf2a2f70365"},
        {0x2b48e08u, 0x69e680u, 0x13u, "travel_stopped",
         "5e292f105aac6f476f52fe055643914915a8cc5e81535bbe4039027ee80ac611"},
        {0x2b48dd0u, 0x69e620u, 0x13u, "charge_aborted",
         "52df18567a5d75d8fea7d00120ef353ade30582371807e2be31ae6e8c9f7fc3c"},
        {0x2bafd88u, 0x973ee0u, 0x13u, "start_boost",
         "93809eb2738428d7911d738227a6b9cac3d8e7f67b233d53ff1ee6866a8e7ab9"},
        {0x2ae9930u, 0x4b6a60u, 0x13u, "stop_boost",
         "2968378aa525c874e9554221bdba597e5b786ee647f8d5789c43729869ac4ba8"}};
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, saved, time, now, data;
    uint32_t kind, ui, chain[4];
} motion_event_row_t;
static motion_event_row_t *motion_event_ring;
static volatile LONG64 motion_event_rows;
static unsigned motion_event_swapped;
typedef uint64_t (*motion_event_fn)(void *, void *, void *, double);
static void motion_event_note(unsigned kind, const unsigned char *event, const unsigned char *target,
                              double time) {
    if (!motion_event_ring || !target) {
        return;
    }
    uint64_t id = *(const uint64_t *)(target + 8);
    unsigned i = 0;
    for (; i < motion_watch_count; i++) {
        if (motion_watch_runtime[i] && motion_watch_runtime[i] == id) {
            break;
        }
    }
    if (i == motion_watch_count) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&motion_event_rows) - 1;
    motion_event_row_t *r = &motion_event_ring[(uint64_t)index % MOTION_EVENT_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->saved = motion_watch_saved[i];
    r->kind = kind;
    memcpy(&r->time, &time, 8);
    r->now = 0;
    r->data = 0;
    r->ui = GetCurrentThreadId() == ui_thread;
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (tls && tls[0]) {
        read_local((unsigned char *)tls[0] + 0x300, &r->now, 8);
    }
    /* +0x18 exists only in the charge-started (charge end time) and stop-travel (a byte) events. */
    if (event && kind == 2) {
        read_local(event + 0x18, &r->data, 8);
    } else if (event && kind == 1) {
        read_local(event + 0x18, &r->data, 1);
    }
    motion_chain(0, r->chain, 4);
    InterlockedExchange64(&r->ready, index + 1);
}
#define MOTION_EVENT_FORWARD(i)                                                                        \
    static uint64_t motion_event_forward##i(void *event, void *target, void *sender, double time) {    \
        motion_event_note(i, event, target, time);                                                     \
        return ((motion_event_fn)(void *)(X4P(motion_event_kinds[i].dispatch)))(event, target, sender, \
                                                                                time);                 \
    }
MOTION_EVENT_FORWARD(0)
MOTION_EVENT_FORWARD(1)
MOTION_EVENT_FORWARD(2)
MOTION_EVENT_FORWARD(3)
MOTION_EVENT_FORWARD(4)
MOTION_EVENT_FORWARD(5)
MOTION_EVENT_FORWARD(6)
MOTION_EVENT_FORWARD(7)
static void *motion_event_forwarder(unsigned i) {
    void *f[MOTION_EVENT_KINDS] = {(void *)motion_event_forward0, (void *)motion_event_forward1,
                                   (void *)motion_event_forward2, (void *)motion_event_forward3,
                                   (void *)motion_event_forward4, (void *)motion_event_forward5,
                                   (void *)motion_event_forward6, (void *)motion_event_forward7};
    return f[i];
}
static int motion_event_swap(unsigned i, void *expected, void *value) {
    unsigned char *p = X4P(motion_event_kinds[i].vtable) + 0x10;
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int motion_event_pins(void) {
    for (unsigned i = 0; i < MOTION_EVENT_KINDS; i++) {
        if (!hash_ok(X4P(motion_event_kinds[i].dispatch), motion_event_kinds[i].size,
                     motion_event_kinds[i].sha)) {
            return 0;
        }
    }
    return 1;
}
static int motion_event_owned(void) {
    for (unsigned i = 0; i < MOTION_EVENT_KINDS; i++) {
        if ((motion_event_swapped & (1u << i)) &&
            *(void **)(X4P(motion_event_kinds[i].vtable) + 0x10) != motion_event_forwarder(i)) {
            return 0;
        }
    }
    return 1;
}
static int motion_event_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_event_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_event_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_EVENT_RING && index < (uint64_t)(count - (LONG64)MOTION_EVENT_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const motion_event_row_t *r = &motion_event_ring[index % MOTION_EVENT_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0; /* still being written */
    }
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_text(&row, "event", r->kind < MOTION_EVENT_KINDS ? motion_event_kinds[r->kind].name : "?");
    status_hex64(&row, "time", r->time);
    status_hex64(&row, "now", r->now);
    status_hex64(&row, "data", r->data);
    status_uint(&row, "ui", r->ui);
    status_key(&row, "chain");
    status_append_hex_digits(&row, r->chain[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[2], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[3], 8);
    return status_end(&row);
}
static int motion_target_swap(unsigned i, void *expected, void *value) {
    unsigned char *p = X4P(motion_target_entries[i]);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int motion_target_pins(void) {
    return hash_ok(X4P(MOTION_TARGET_SET), 0x31,
                   "0d2c642e7809f6d293ce4b5bcaee47a8443e49fb4ab7c644df2b8f0a0f475e73");
}
static int motion_target_owned(void) {
    for (unsigned i = 0; i < MOTION_TARGET_ENTRIES; i++) {
        if ((motion_target_swapped & (1u << i)) &&
            *(void **)(X4P(motion_target_entries[i])) != (void *)motion_target_set) {
            return 0;
        }
    }
    return 1;
}
static void motion_order_restore(void);

/* ---- Arming the order, refresh, target and event hooks ---- */

/* After the watch list, before the first admitted frame, on the MoveWorker. */
static int motion_order_arm(void) {
    if (motion_order_installed) {
        return 1;
    }
    if (!motion_watch_armed || stats.issued || GetCurrentThreadId() != ui_thread || !motion_order_pins() ||
        !motion_target_pins() || !motion_event_pins() || !motion_refresh_pins()) {
        return 0;
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        if (motion_refresh_state(i) != 0) {
            return 0;
        }
    }
    for (unsigned i = 0; i < MOTION_EVENT_KINDS; i++) {
        if (*(void **)(X4P(motion_event_kinds[i].vtable) + 0x10) !=
            (void *)(X4P(motion_event_kinds[i].dispatch))) {
            return 0;
        }
    }
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        if (motion_order_state(i) != 0) {
            return 0;
        }
    }
    for (unsigned i = 0; i < MOTION_TARGET_ENTRIES; i++) {
        if (*(void **)(X4P(motion_target_entries[i])) != (void *)(X4P(MOTION_TARGET_SET))) {
            return 0;
        }
    }
    if (!motion_order_ring) {
        motion_order_ring = VirtualAlloc(NULL, sizeof(motion_order_row_t) * MOTION_ORDER_RING,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!motion_target_ring) {
        motion_target_ring = VirtualAlloc(NULL, sizeof(motion_target_row_t) * MOTION_TARGET_RING,
                                          MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!motion_event_ring) {
        motion_event_ring = VirtualAlloc(NULL, sizeof(motion_event_row_t) * MOTION_EVENT_RING,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!motion_refresh_ring) {
        motion_refresh_ring = VirtualAlloc(NULL, sizeof(motion_refresh_row_t) * MOTION_REFRESH_RING,
                                           MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!motion_order_stubs) {
        motion_order_stubs = motion_order_page();
    }
    if (!motion_order_ring || !motion_target_ring || !motion_event_ring || !motion_refresh_ring ||
        !motion_order_stubs) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(motion_order_stubs, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *t = motion_order_targets(i);
        memcpy(motion_order_stubs + 0x20u * i, jump, 6);
        memcpy(motion_order_stubs + 0x20u * i + 6, &t, 8);
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *t = motion_refresh_target(i);
        memcpy(motion_refresh_stub(i), jump, 6);
        memcpy(motion_refresh_stub(i) + 6, &t, 8);
    }
    if (!VirtualProtect(motion_order_stubs, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), motion_order_stubs, 0x1000);
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        if (!motion_order_cas(motion_order_sites[i],
                              motion_order_rel(motion_order_sites[i], X4P(MOTION_ORDER_QUEUE)),
                              motion_order_rel(motion_order_sites[i], motion_order_stubs + 0x20u * i))) {
            for (unsigned j = 0; j < i; j++) {
                if (motion_order_done[j] &&
                    motion_order_cas(motion_order_sites[j],
                                     motion_order_rel(motion_order_sites[j], motion_order_stubs + 0x20u * j),
                                     motion_order_rel(motion_order_sites[j], X4P(MOTION_ORDER_QUEUE)))) {
                    motion_order_done[j] = 0;
                }
            }
            return 0;
        }
        motion_order_done[i] = 1;
    }
    for (unsigned i = 0; i < MOTION_TARGET_ENTRIES; i++) {
        if (!motion_target_swap(i, X4P(MOTION_TARGET_SET), (void *)motion_target_set)) {
            for (unsigned j = 0; j < i; j++) {
                if (motion_target_swap(j, (void *)motion_target_set, X4P(MOTION_TARGET_SET))) {
                    motion_target_swapped &= ~(1u << j);
                }
            }
            for (unsigned j = 0; j < MOTION_ORDER_SITES; j++) {
                if (motion_order_done[j] &&
                    motion_order_cas(motion_order_sites[j],
                                     motion_order_rel(motion_order_sites[j], motion_order_stubs + 0x20u * j),
                                     motion_order_rel(motion_order_sites[j], X4P(MOTION_ORDER_QUEUE)))) {
                    motion_order_done[j] = 0;
                }
            }
            return 0;
        }
        motion_target_swapped |= 1u << i;
    }
    for (unsigned i = 0; i < MOTION_EVENT_KINDS; i++) {
        if (!motion_event_swap(i, X4P(motion_event_kinds[i].dispatch), motion_event_forwarder(i))) {
            for (unsigned j = 0; j < i; j++) {
                if (motion_event_swap(j, motion_event_forwarder(j), X4P(motion_event_kinds[j].dispatch))) {
                    motion_event_swapped &= ~(1u << j);
                }
            }
            for (unsigned j = 0; j < MOTION_TARGET_ENTRIES; j++) {
                if ((motion_target_swapped & (1u << j)) &&
                    motion_target_swap(j, (void *)motion_target_set, X4P(MOTION_TARGET_SET))) {
                    motion_target_swapped &= ~(1u << j);
                }
            }
            for (unsigned j = 0; j < MOTION_ORDER_SITES; j++) {
                if (motion_order_done[j] &&
                    motion_order_cas(motion_order_sites[j],
                                     motion_order_rel(motion_order_sites[j], motion_order_stubs + 0x20u * j),
                                     motion_order_rel(motion_order_sites[j], X4P(MOTION_ORDER_QUEUE)))) {
                    motion_order_done[j] = 0;
                }
            }
            return 0;
        }
        motion_event_swapped |= 1u << i;
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        if (!motion_order_cas(motion_refresh_sites[i],
                              motion_order_rel(motion_refresh_sites[i], X4P(MOTION_REFRESH_FN)),
                              motion_order_rel(motion_refresh_sites[i], motion_refresh_stub(i)))) {
            motion_order_restore();
            return 0;
        }
        motion_refresh_done[i] = 1;
    }
    motion_order_installed = 1;
    return 1;
}
