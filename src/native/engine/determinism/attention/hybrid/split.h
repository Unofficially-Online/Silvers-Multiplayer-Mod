/* Hybrid sectors, part: the owners, the split latch and the boundary. */

/* ---- The split: owner, latch, boundary ---- */

static int hyb_fail(const char *why) {
    if (!InterlockedCompareExchange64(&hyb_failures, 0, 0)) {
        hyb_why = why;
    }
    InterlockedIncrement64(&hyb_failures);
    return 0;
}
static int hyb_check(void) {
    return !InterlockedCompareExchange64(&hyb_failures, 0, 0);
}
static int hyb_owner(void) {
    return hyb_local >= 1 && hyb_local <= HYB_SLOTS && ((hyb_owned >> (hyb_local - 1)) & 1u);
}
static uint64_t hyb_qpc_us(void) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return frequency.QuadPart > 0 ? (uint64_t)((unsigned __int128)(uint64_t)now.QuadPart * 1000000u /
                                               (uint64_t)frequency.QuadPart)
                                  : 0;
}
/* Index+1 of the owned sector holding p (p itself or one of its +0x70 ancestors), 0 when none. */
static unsigned hyb_inside(const unsigned char *p) {
    for (unsigned depth = 0; p && depth < 17; depth++) {
        for (unsigned k = 0; k < HYB_SLOTS; k++) {
            if (hyb_sector[k] && p == hyb_sector[k]) {
                return k + 1;
            }
        }
        if (!x4_component_read_parent_at(p, &p, 8)) {
            return 0;
        }
    }
    return 0;
}
/* The first ancestor (p included) of the class, through the object's own IsOfClass (vtable +0x11e8). */
static unsigned char *hyb_ancestor(unsigned char *p, int klass) {
    for (unsigned depth = 0; p && depth < 17; depth++) {
        void **vtable = NULL;
        int (*is_a)(void *, int) = NULL;
        if (!read_local(p, &vtable, 8) || !vtable ||
            !read_local((unsigned char *)vtable + 0x11e8, &is_a, 8) || !is_a) {
            return NULL;
        }
        if (is_a(p, klass)) {
            return p;
        }
        if (!x4_component_read_parent_at(p, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* View point i of the latched list counts for the object: every point but this client's owned one, the
 * owned one only inside its own sector. Called under view_lock (view_points/evaluate.h view_evaluate). */
static int hyb_point_counts(unsigned i, const void *object) {
    if (!hyb_active || hyb_joined || hyb_view_index < 0 || (int)i != hyb_view_index) {
        return 1;
    }
    if (hyb_inside(object) == hyb_local) {
        InterlockedIncrement64(&hyb_eval_inside);
        return 1;
    }
    InterlockedIncrement64(&hyb_eval_outside);
    return 0;
}
/* Latch helpers (view_frame_locked, under view_lock): another client's owned slot is no view point here;
 * this client's own owned slot is, and its index is remembered. */
static int hyb_latch_skip(unsigned slot_index) {
    return hyb_active && !hyb_joined && slot_index < HYB_SLOTS && ((hyb_owned >> slot_index) & 1u) &&
           slot_index + 1 != hyb_local;
}
static int hyb_latch_own(unsigned slot_index) {
    return hyb_active && !hyb_joined && slot_index < HYB_SLOTS && ((hyb_owned >> slot_index) & 1u) &&
           slot_index + 1 == hyb_local;
}
/* The latch of the first tick >= T: every owned slot's sector, the same on every client (the slot ships
 * are shared state up to here). 1 when the split starts at this latch. */
static int hyb_latch_begin(uint64_t tick) {
    if (hyb_active && !hyb_joined && hyb_back && tick >= hyb_back && hyb_check()) {
        hyb_joined = 1;
        return 1;
    }
    if (!hyb_armed || hyb_active || !hyb_check() || tick < hyb_tick) {
        return 0;
    }
    if (!pilot_slot_count) {
        return hyb_fail("no_slots");
    }
    unsigned char *sectors[HYB_SLOTS] = {0};
    uint64_t runtimes[HYB_SLOTS] = {0}, keys[HYB_SLOTS] = {0};
    for (unsigned i = 0; i < HYB_SLOTS; i++) {
        if (!((hyb_owned >> i) & 1u)) {
            continue;
        }
        if (i >= pilot_slot_count) {
            return hyb_fail("owner_slot");
        }
        pilot_slot *s = &pilot_slots[i];
        uint64_t id = 0;
        if (!s->resolved || !s->object || !read_local(s->object + 8, &id, 8) || id != s->runtime) {
            return hyb_fail("owner_lost");
        }
        unsigned char *sector = hyb_ancestor(s->object, HYB_SECTOR_CLASS);
        if (!sector || !read_local(sector + 8, &runtimes[i], 8) || !runtimes[i]) {
            return hyb_fail("owner_sector");
        }
        for (unsigned j = 0; j < i; j++) {
            if (sectors[j] == sector) {
                return hyb_fail("shared_sector");
            }
        }
        if (!(keys[i] = world_identity_portable(runtimes[i]))) {
            return hyb_fail("sector_key");
        }
        sectors[i] = sector;
    }
    memcpy(hyb_sector, sectors, sizeof(sectors));
    memcpy(hyb_sector_runtime, runtimes, sizeof(runtimes));
    memcpy(hyb_sector_key, keys, sizeof(keys));
    hyb_active = 1;
    hyb_started = tick;
    return 1;
}
/* After every latch from T on: the boundary of H1 (no handover). */
static void hyb_latch_check(void) {
    if (!hyb_active || hyb_joined || !hyb_check()) {
        return;
    }
    for (unsigned i = 0; i < HYB_SLOTS; i++) {
        if (hyb_sector[i]) {
            uint64_t id = 0;
            if (!read_local(hyb_sector[i] + 8, &id, 8) || id != hyb_sector_runtime[i]) {
                hyb_fail("sector_lost");
                return;
            }
        }
    }
    for (unsigned i = 0; i < pilot_slot_count && i < HYB_SLOTS; i++) {
        pilot_slot *s = &pilot_slots[i];
        const int owned = (hyb_owned >> i) & 1u;
        uint64_t id = 0;
        const int live = s->resolved && s->object && read_local(s->object + 8, &id, 8) && id == s->runtime;
        if (!live) {
            if (owned) {
                hyb_fail("owner_lost");
                return;
            }
            continue;
        }
        const unsigned in = hyb_inside(s->object);
        if (owned && in != i + 1) {
            hyb_fail("owner_left");
            return;
        }
        if (!owned && in) {
            hyb_fail("other_entered");
            return;
        }
    }
}
static int hyb_slot_private(unsigned slot) {
    return hyb_active && slot >= 1 && slot <= HYB_SLOTS && ((hyb_owned >> (slot - 1)) & 1u);
}
