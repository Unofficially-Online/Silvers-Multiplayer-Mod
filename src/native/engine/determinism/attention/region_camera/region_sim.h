/* Region camera, part: region 'sim' and region_sim: the region pass's view point and its cell zones from the
 * simulation. */

/* region 'sim': the region pass's view point, its sector, its cluster and its position in that cluster come
 * from the simulation, not from the published view caches, which follow what a client draws. The three calls
 * of 0xeea8a0 go through stubs: sector and cluster by the +0x70 parents, the position by
 * GetTransformRelativeTo at the pass's game time. Each pass also reads the cached answers and counts where
 * they differ (region_sim=). Without a stand-in the calls are X4's. Limits: a camera with no sector ancestor
 * (a highway) takes X4's cached walk. */
#define RC_RSIM_SECTOR_CALL 57u /* 0xeea9c2 in 0xeea8a0: 0xcd350(viewpoint, &sector, 1) */
#define RC_RSIM_CLUSTER_CALL 58u /* 0xeeaa15: 0x490040(sector, &cluster, 0) */
#define RC_RSIM_POSITION_CALL 59u /* 0xeeaa3d: 0x9fcc10(-, &position, cluster) */
#define RC_VIEW_INDEX RCF_VIEW_INDEX /* g_ComponentViewCacheIndex (the published bank) */
#define RC_VIEW_INDEX_ALT RCF_VIEW_INDEX_ALT /* the bank of a thread with a view (TLS+0x314) */
static int rc_rsim; /* 'sim' */
static void
        *volatile rc_rsim_view; /* field stores: the view point of an extra store's pass (region thread), else NULL */
static uint64_t rc_fs_cluster_id; /* field stores: the holder cluster's ID the pass in progress asked for */
static void *rc_rsim_object; /* the view point of the pass in progress (region thread) */
static volatile LONG64 rc_rsim_parents, rc_rsim_moved;
static float rc_rsim_max;
typedef void **(*rc_rsim_ancestor_fn)(void *, void **, unsigned char);
typedef float *(*rc_rsim_position_fn)(void *, float *, void *);
static rc_rsim_ancestor_fn rc_rsim_ancestor_native[2]; /* tests only: 0xcd350, 0x490040 */
static rc_rsim_position_fn rc_rsim_position_native; /* tests only: 0x9fcc10 */
/* X4's reference on a component it hands out: state +0x44 1 -> 2, count +0x40 up (0x3d91e0, 0xcd350). */
static void rc_addref(unsigned char *p) {
    InterlockedCompareExchange((volatile LONG *)(p + 0x44), 2, 1);
    InterlockedIncrement((volatile LONG *)(p + 0x40));
}
/* The bank of the calling thread's view cache reads (0x3d91e0's choice). */
static unsigned rc_view_bank(void) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    int32_t view = 0;
    uint32_t index = 0;
    if (tls && tls[0]) {
        memcpy(&view, (unsigned char *)tls[0] + 0x314, 4);
    }
    read_local(X4P((view ? RC_VIEW_INDEX_ALT : RC_VIEW_INDEX)), &index, 4);
    return index & 1u;
}
/* 0x3d91e0 without the reference: the first cached ancestor of the class (the object itself first when self).
 * */
static void *rc_cached_ancestor(void *object, int klass, int self) {
    const unsigned bank = rc_view_bank();
    unsigned char *p = object;
    if (!self && p && !read_local(p + 0xe0 + bank * 0x80u, &p, 8)) {
        return NULL;
    }
    for (unsigned depth = 0; p && depth < 32; depth++) {
        if (rc_is_class(p, klass)) {
            return p;
        }
        if (!read_local(p + 0xe0 + bank * 0x80u, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
static void **rc_rsim_ancestor(unsigned which, void *object, void **out, unsigned char self) {
    const unsigned call = which ? RC_RSIM_CLUSTER_CALL : RC_RSIM_SECTOR_CALL;
    const int klass = which ? 0xf : 0x58;
    InterlockedIncrement64(&rc_stub_calls[call]);
    void *const extra = which ? NULL : rc_rsim_view;
    if (!rc_rsim || !object || !rc_standin(rc_manager_camera())) {
        if (!which) {
            rc_rsim_object = object;
        }
        rc_rsim_ancestor_fn native = rc_rsim_ancestor_native[which]
                                             ? rc_rsim_ancestor_native[which]
                                             : (rc_rsim_ancestor_fn)(void *)(X4P(rc_calls[call].target));
        return native(object, out, self);
    }
    void *const from = extra ? extra : object;
    void *start = from;
    if (!self && start && !read_local((unsigned char *)start + 0x70, &start, 8)) {
        start = NULL;
    }
    unsigned char *const found = start ? rc_ancestor(start, klass) : NULL;
    if (!extra && rc_cached_ancestor(object, klass, self) != found) {
        InterlockedIncrement64(&rc_rsim_parents);
    }
    if (found) {
        rc_addref(found);
    }
    if (!which) {
        rc_rsim_object = from;
    } else {
        uint64_t id = 0;
        if (found) {
            read_local(found + 8, &id, 8);
        }
        rc_fs_cluster_id = id;
    }
    *out = found;
    return out;
}
static void **rc_rsim_sector(void *object, void **out, unsigned char self) {
    return rc_rsim_ancestor(0, object, out, self);
}
/* EffectField::vfunc10 spawns its effect when the player object is within the field's distance of a random
 * point, by the player's cached pose. With 'sim' the distance comes from the simulation's transform at the
 * thread's game time; counted where the cached answer differed by more than 1 m (effects=). */
/* 0xee096d in EffectField::vfunc10: 0x3e0e70(player, &point, region, 1, -, 0.0) */
#define RC_RSIM_EFFECT_CALL 67u
typedef float (*rc_rsim_distance_fn)(void *, float *, void *, uint32_t, uint64_t, float);
static rc_rsim_distance_fn rc_rsim_distance_native; /* tests only: 0x3e0e70 */
static volatile LONG64 rc_rsim_effects;
static float rc_rsim_distance(void *object, float *point, void *space, uint32_t flag, uint64_t e, float f) {
    InterlockedIncrement64(&rc_stub_calls[RC_RSIM_EFFECT_CALL]);
    rc_rsim_distance_fn native =
            rc_rsim_distance_native
                    ? rc_rsim_distance_native
                    : (rc_rsim_distance_fn)(void *)(X4P(rc_calls[RC_RSIM_EFFECT_CALL].target));
    if (!rc_rsim || !object || !point || !space || flag != 1u || f != 0.0f ||
        !rc_standin(rc_manager_camera())) {
        return native(object, point, space, flag, e, f);
    }
    __declspec(align(16)) float m[16];
    rc_gtr(object, m, rc_thread_time(), space);
    const float dx = m[0] - point[0], dy = m[1] - point[1], dz = m[2] - point[2],
                d = dx * dx + dy * dy + dz * dz;
    const float cached = native(object, point, space, flag, e, f),
                gap = sqrtf(fabsf(d)) - sqrtf(fabsf(cached));
    if (!(fabsf(gap) <= 1.0f)) {
        InterlockedIncrement64(&rc_rsim_effects);
    }
    return d;
}
static void **rc_rsim_cluster(void *object, void **out, unsigned char self) {
    return rc_rsim_ancestor(1, object, out, self);
}
/* region_sim (armed with region 'sim'): an entry's generation tests its cell zone's sector and removal
 * through the zone's published view cache, which follows what a client draws. Two jumps answer both from the
 * simulation (tz_live_sector, determinism/navigation/tempzone_order.h): rc_rsim_zone_sector at the sector
 * test, rc_rsim_zone_kept at the removal test. Only non-volatile registers carry over where X4 is rejoined.
 * 'view' or no stand-in: X4's tests. Counted where X4's answer would have differed (status region_sim
 * ...,zones:N/calls). */
static volatile LONG64 rc_rsim_zone_calls, rc_rsim_zones;
static uint32_t rc_rsim_zone_view(void *zone) {
    uint32_t flags = 0;
    read_local((unsigned char *)zone + 0x11cu + rc_view_bank() * 0x80u, &flags, 4);
    return flags;
}
/* 0: X4's test; 1: untested (not attached); else the zone's live sector. */
static uintptr_t rc_rsim_zone_sector(void *zone) {
    InterlockedIncrement64(&rc_rsim_zone_calls);
    if (!rc_rsim || !zone || !rc_standin(rc_manager_camera())) {
        return 0;
    }
    unsigned char *const live = tz_live_sector((const unsigned char *)zone);
    const int tested = (rc_rsim_zone_view(zone) & 0x10000u) != 0;
    if (tested != (live != NULL) || (tested && rc_cached_ancestor(zone, 0x58, 0) != (void *)live)) {
        InterlockedIncrement64(&rc_rsim_zones);
    }
    return live ? (uintptr_t)live : 1u;
}
/* 0: X4's test; 1: the generation goes on (attached); 2: left (not attached). */
static unsigned rc_rsim_zone_kept(void *zone) {
    InterlockedIncrement64(&rc_rsim_zone_calls);
    if (!rc_rsim || !zone || !rc_standin(rc_manager_camera())) {
        return 0;
    }
    const int live = tz_live_sector((const unsigned char *)zone) != NULL;
    if (((rc_rsim_zone_view(zone) & 0x40000u) != 0) == live) {
        InterlockedIncrement64(&rc_rsim_zones);
    }
    return live ? 1u : 2u;
}
/* The 0xee799f thunk (0x70 bytes, rel32 jumps back from where it lies): sub rsp,0x40 (16-aligned as the body is), rax rcx
 * rdx r8 kept (set after the call at 0xee78c9, read at 0xee799f..0xee79b9), rc_rsim_zone_sector(rsi) into r9; 0: X4's test,
 * 1: untested, else found. */
static unsigned rc_rsim_zone_stub_bytes(unsigned char *p, const unsigned char *at) {
    static const unsigned char head[] = {0x48, 0x83, 0xec, 0x40, 0x48, 0x89, 0x44, 0x24, 0x20, 0x48,
                                         0x89, 0x4c, 0x24, 0x28, 0x48, 0x89, 0x54, 0x24, 0x30, 0x4c,
                                         0x89, 0x44, 0x24, 0x38, 0x48, 0x89, 0xf1, 0x48, 0xb8};
    static const unsigned char after[] = {
            0xff, 0xd0, 0x49, 0x89, 0xc1, 0x48, 0x8b, 0x44, 0x24, 0x20, 0x48, 0x8b, 0x4c,
            0x24, 0x28, 0x48, 0x8b, 0x54, 0x24, 0x30, 0x4c, 0x8b, 0x44, 0x24, 0x38, 0x48,
            0x83, 0xc4, 0x40, 0x49, 0x83, 0xf9, 0x01, 0x72, 0x12, 0x74, 0x0b, 0x4c, 0x89,
            0xcb, 0x41, 0xb4, 0x01, 0xe9, 0,    0,    0,    0, /* found: rbx, on at 0xee7a6f */
            0xe9, 0,    0,    0,    0, /* untested: 0xee7aaf */
            0xf7, 0x84, 0x30, 0x1c, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x0f, 0x84,
            0,    0,    0,    0,    0xe9, 0,    0,    0,    0}; /* X4's test */
    unsigned n = 0;
    void *fn = (void *)rc_rsim_zone_sector;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &fn, 8);
    n += 8;
    const unsigned base = n;
    memcpy(p + n, after, sizeof(after));
    n += sizeof(after);
    const unsigned rel[4] = {base + 44, base + 49, base + 66, base + 71},
                   to[4] = {RCF_ZONE_SECTOR_FOUND, RCF_ZONE_SECTOR_UNTESTED, RCF_ZONE_SECTOR_UNTESTED,
                            RCF_ZONE_SECTOR_WALK};
    for (unsigned i = 0; i < 4; i++) {
        int32_t d = (int32_t)((intptr_t)(X4P(to[i])) - (intptr_t)(at + rel[i] + 4));
        memcpy(p + rel[i], &d, 4);
    }
    return n;
}
/* The 0xee7df4 thunk (0x3a bytes): reached after the call at 0xee7b51 (0x490040), rax the zone and rcx the bank's offset
 * kept for X4's test; rc_rsim_zone_kept(rax) in rdx: 0 X4's test, 1 on at 0xee7e05, 2 left at 0xee9f3b. */
static unsigned rc_rsim_kept_stub_bytes(unsigned char *p, const unsigned char *at) {
    static const unsigned char head[] = {0x48, 0x83, 0xec, 0x30, 0x48, 0x89, 0x44, 0x24, 0x20, 0x48,
                                         0x89, 0x4c, 0x24, 0x28, 0x48, 0x89, 0xc1, 0x48, 0xb8};
    static const unsigned char after[] = {
            0xff, 0xd0, 0x48, 0x89, 0xc2, 0x48, 0x8b, 0x44, 0x24, 0x20, 0x48, 0x8b, 0x4c, 0x24, 0x28,
            0x48, 0x83, 0xc4, 0x30, 0x48, 0x83, 0xfa, 0x01, 0x72, 0x0b, 0x0f, 0x87, 0,    0,    0,
            0,    0xe9, 0,    0,    0,    0,    0xf7, 0x84, 0x01, 0x1c, 0x01, 0x00, 0x00, 0x00, 0x00,
            0x04, 0x00, 0x0f, 0x85, 0,    0,    0,    0,    0xe9, 0,    0,    0,    0};
    unsigned n = 0;
    void *fn = (void *)rc_rsim_zone_kept;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &fn, 8);
    n += 8;
    const unsigned base = n;
    memcpy(p + n, after, sizeof(after));
    n += sizeof(after);
    const unsigned rel[4] = {base + 27, base + 32, base + 49, base + 54},
                   to[4] = {RCF_ZONE_REMOVED_SKIP, RCF_ZONE_REMOVED_KEEP, RCF_ZONE_REMOVED_SKIP,
                            RCF_ZONE_REMOVED_KEEP};
    for (unsigned i = 0; i < 4; i++) {
        int32_t d = (int32_t)((intptr_t)(X4P(to[i])) - (intptr_t)(at + rel[i] + 4));
        memcpy(p + rel[i], &d, 4);
    }
    return n;
}
static float *rc_rsim_position(void *unused, float *out, void *cluster) {
    InterlockedIncrement64(&rc_stub_calls[RC_RSIM_POSITION_CALL]);
    rc_rsim_position_fn native =
            rc_rsim_position_native
                    ? rc_rsim_position_native
                    : (rc_rsim_position_fn)(void *)(X4P(rc_calls[RC_RSIM_POSITION_CALL].target));
    void *const view = rc_rsim_object;
    if (!rc_rsim || !cluster || !view || !rc_standin(rc_manager_camera())) {
        return native(unused, out, cluster);
    }
    __declspec(align(16)) float m[16];
    rc_gtr(view, m, rc_thread_time(), cluster);
    if (!rc_rsim_view) {
        __declspec(align(16)) float cached[4] = {0, 0, 0, 0};
        native(unused, cached, cluster);
        const float dx = cached[0] - m[0], dy = cached[1] - m[1], dz = cached[2] - m[2],
                    d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!(d <= 0.5f)) {
            InterlockedIncrement64(&rc_rsim_moved);
        }
        if (d > rc_rsim_max || d != d) {
            rc_rsim_max = d == d ? d : 3.0e38f;
        }
    }
    out[0] = m[0];
    out[1] = m[1];
    out[2] = m[2];
    out[3] = 0;
    return out;
}
