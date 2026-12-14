/* Motion watch, part: zone members (native_gate_motion_watch_zones). At every world capture each ship
 * whose parent chain reaches a watched zone joins the list by its portable key, until a capture no longer
 * finds it. */

/* Members take the slots after the static list; a freed member slot is reused. */
#define MOTION_ZONE_MAX 4u
#define MOTION_ZONE_DEPTH 8u
static uint64_t motion_zone_saved[MOTION_ZONE_MAX], motion_zone_runtime[MOTION_ZONE_MAX];
static unsigned motion_zone_count, motion_zone_resolved, motion_zone_unresolved;
static unsigned char motion_watch_member[MOTION_WATCH_MAX]; /* 1: joined through a zone */
/* the capture tick that last found the member in a zone */
static uint64_t motion_watch_seen[MOTION_WATCH_MAX];
static uint64_t motion_zone_capture, motion_zone_joins, motion_zone_leaves, motion_zone_gone,
        motion_zone_full;
/* Ship Small, Medium, Large, ExtraLarge */
static const uint32_t motion_zone_ship_types[4] = {0x2b7feb8u, 0x2b82440u, 0x2b9bff8u, 0x2b99a88u};
static void motion_zone_note(uint64_t tick, const world_hash_item *item, unsigned char *object);
/* gate.motion_watch_zone(saved): one more zone, before the first admitted step. */
static int motion_watch_zone_add(uint64_t saved) {
    if (!saved || motion_zone_count >= MOTION_ZONE_MAX || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!hash_ok(X4P(0xced70), 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36")) {
        return 0;
    }
    for (unsigned i = 0; i < motion_zone_count; i++) {
        if (motion_zone_saved[i] == saved) {
            return 1;
        }
    }
    if (!motion_watch_ring) {
        motion_watch_ring = VirtualAlloc(NULL, sizeof(motion_watch_row_t) * MOTION_WATCH_RING,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!motion_watch_ring) {
            return 0;
        }
    }
    motion_zone_saved[motion_zone_count++] = saved;
    motion_watch_armed = 1;
    world_hash_member_note = motion_zone_note;
    return 1;
}
/* native_gate_motion_watch_zones_xs: the members are the zone's ShipExtraSmall instead (its real traffic:
 * police, ships that left their lane). Not both: the watch has 96 places, and a wharf's zone held 48 larger
 * ships and 71 XS at once. */
#define MOTION_ZONE_XS_TYPE 0x2b7d738u
static int motion_zone_xs;
static int motion_watch_zone_xs(void) {
    if (!motion_zone_count || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    motion_zone_xs = 1;
    return 1;
}
/* A member's class: S to XL, or XS when asked. */
static int motion_zone_ship(uint32_t type) {
    if (motion_zone_xs) {
        return type == MOTION_ZONE_XS_TYPE;
    }
    for (unsigned i = 0; i < sizeof(motion_zone_ship_types) / sizeof(*motion_zone_ship_types); i++) {
        if (motion_zone_ship_types[i] == type) {
            return 1;
        }
    }
    return 0;
}
/* A capture's item (MoveWorker, in the probe's capture). Items come in key order, so members join in the same
 * order on every client. */
static void motion_zone_note(uint64_t tick, const world_hash_item *item, unsigned char *object) {
    if (!motion_zone_count || !item || !object || !item->saved || !motion_zone_ship(item->type) ||
        GetCurrentThreadId() != ui_thread) {
        return;
    }
    if (!motion_zone_resolved) {
        motion_zone_resolved =
                1; /* identities are complete after the load: one reverse scan per zone and run */
        for (unsigned z = 0; z < motion_zone_count; z++) {
            if (!(motion_zone_runtime[z] = pilot_reverse(motion_zone_saved[z]))) {
                ++motion_zone_unresolved;
            }
        }
    }
    motion_zone_capture = tick;
    unsigned char *at = object;
    int under = 0;
    for (unsigned depth = 0; depth < MOTION_ZONE_DEPTH && !under; depth++) {
        unsigned char *parent = NULL;
        uint64_t id = 0;
        if (!world_hash_reader(at + 0x70, &parent, 8) || !parent || !world_hash_reader(parent + 8, &id, 8) ||
            !id) {
            break;
        }
        for (unsigned z = 0; z < motion_zone_count; z++) {
            if (motion_zone_runtime[z] && motion_zone_runtime[z] == id) {
                under = 1;
            }
        }
        at = parent;
    }
    if (!under) {
        return;
    }
    unsigned slot = MOTION_WATCH_MAX;
    for (unsigned i = 0; i < motion_watch_count; i++) {
        if (motion_watch_saved[i] == item->saved) {
            if (motion_watch_member[i]) {
                motion_watch_seen[i] = tick;
            }
            return;
        } /* static entries stay as they are */
        if (slot == MOTION_WATCH_MAX && motion_watch_member[i] && !motion_watch_saved[i]) {
            slot = i;
        }
    }
    int append = slot == MOTION_WATCH_MAX;
    if (append) {
        if (motion_watch_count >= MOTION_WATCH_MAX) {
            ++motion_zone_full;
            return;
        }
        slot = motion_watch_count;
    }
    /* Other threads match rows by these words (orders: key, events/refreshes: runtime ID, targets: agent):
     * the key last. */
    motion_watch_agent[slot] = NULL;
    motion_watch_member[slot] = 1;
    motion_watch_seen[slot] = tick;
    motion_spline_front[slot] = NULL;
    motion_spline_ordinal[slot] = 0;
    InterlockedExchange64((volatile LONG64 *)&motion_watch_runtime[slot], (LONG64)item->runtime);
    InterlockedExchange64((volatile LONG64 *)&motion_watch_saved[slot], (LONG64)item->saved);
    if (append) {
        MemoryBarrier();
        motion_watch_count = slot + 1;
    }
    ++motion_zone_joins;
}
/* Member i leaves; its slot is free again. */
static void motion_zone_leave(unsigned i) {
    InterlockedExchange64((volatile LONG64 *)&motion_watch_saved[i], 0);
    InterlockedExchange64((volatile LONG64 *)&motion_watch_runtime[i], 0);
    motion_watch_agent[i] = NULL;
    motion_spline_front[i] = NULL;
    motion_spline_ordinal[i] = 0;
}
/* Before a frame's rows: members the last capture no longer found in a watched zone leave. */
static void motion_zone_expire(void) {
    for (unsigned i = 0; i < motion_watch_count; i++) {
        if (motion_watch_member[i] && motion_watch_saved[i] && motion_watch_seen[i] < motion_zone_capture) {
            motion_zone_leave(i);
            ++motion_zone_leaves;
        }
    }
}
/* The members now in the list. */
static unsigned motion_zone_members(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < motion_watch_count; i++) {
        n += motion_watch_member[i] && motion_watch_saved[i];
    }
    return n;
}
