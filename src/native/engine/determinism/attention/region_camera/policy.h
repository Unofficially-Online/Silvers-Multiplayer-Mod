/* Region camera, part: a stand-in camera's layout, the policy's stand-in per object, the policy rows (diagnostic). */
#ifndef X4MP_RUST_REGION_CAMERA /* this part's C; Rust: src/native/rust/engine (policy) */

/* A stand-in camera at the viewpoint's origin. Only pointers change between
 * writes, each by one aligned store. */
static void rc_write_camera(unsigned char *camera, void *viewpoint) {
    static const float rows[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (unsigned b = 0; b < 2; b++) {
        unsigned char *bank = camera + b * RC_BANK, *entry = bank + 0x40;
        uint64_t capacity = 8, count = 1;
        memcpy(entry + 0x20, rows, sizeof(rows));
        memset(entry + 0x10, 0, 16);
        memcpy(bank + 0x2c0, &capacity, 8);
        memcpy(bank + 0x2d0, &count, 8);
        InterlockedExchangePointer((void *volatile *)(bank + 0x30), viewpoint);
        InterlockedExchangePointer((void *volatile *)entry, viewpoint);
    }
    memset(camera + 0x590, 0, 16);
    memcpy(camera + 0x5a0, rows, sizeof(rows)); /* local PosRot: translation, three rows */
    int32_t mode = 1;
    memcpy(camera + 0x868, &mode, 4);
    InterlockedExchangePointer((void *volatile *)(camera + 0x770), viewpoint);
    InterlockedExchangePointer((void *volatile *)(camera + 0x778), viewpoint);
}
/* The policy's choice for an object: 1 when it sits in view point 2's sector and view point 1 is elsewhere (a
 * mass traffic object through its zone). Hot path: the object is live in the native caller, which walks the
 * same fields itself, so they are read directly here instead of through read_local's system call. */
static int rc_object_two(void *object, unsigned kind) {
    return rc_object_k(object, kind) != 0;
}
/* The stand-in for the object's sector: 1 view point 2's, 2..7 a further one's, 0 view point 1 (or none). */
static int rc_object_k(void *object, unsigned kind) {
    if (!object || !rc_two_sectors()) {
        return 0;
    }
    unsigned char *p = object;
    if (kind == RC_OBJ_R12_TRAFFIC) {
        unsigned char *zone = *(unsigned char *volatile *)(p + 0x108);
        p = zone ? zone : *(unsigned char *volatile *)(p + 0x100);
    }
    void *vp2 = rc_vp2_sector;
    const LONG more = rc_more;
    for (unsigned depth = 0; p && depth < 17; depth++) {
        void **vtable = *(void **volatile *)p;
        rc_is_class_fn is_class = vtable ? (rc_is_class_fn)vtable[0x11e8 / 8] : NULL;
        if (!is_class) {
            return 0;
        }
        if (is_class(p, 0x58)) {
            if (p == vp2) {
                return 1;
            }
            for (LONG k = 2; k < 2 + more && k < (LONG)VIEW_MAX; k++) {
                if (p == rc_k_sector[k]) {
                    return (int)k;
                }
            }
            return 0;
        }
        p = *(unsigned char *volatile *)(p + 0x70);
    }
    return 0;
}
static void *rc_k_cluster_of(unsigned k) {
    return k == 1 ? rc_vp2_cluster : k < VIEW_MAX ? rc_k_cluster[k] : NULL;
}
/* A policy row (diagnostic) for an object the policy decided on. */
static void rc_pick_note_full(uint32_t site, void *object, unsigned kind, int two, const float *pos,
                              const uint32_t *ab) {
    if (!rc_pick_rows_ticks || stats.issued < rc_pick_rows_from ||
        stats.issued > rc_pick_rows_from + rc_pick_rows_ticks) {
        return;
    }
    rc_pick_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.site = site;
    r.two = (unsigned char)two;
    if (pos) {
        r.has_pos = 1;
        memcpy(r.pos, pos, 12);
    }
    if (ab) {
        r.has_ab = 1;
        r.a = ab[0];
        r.b = ab[1];
        r.pend = ab[2];
    }
    unsigned char *p = object;
    if (p && kind == RC_OBJ_R12_TRAFFIC) {
        unsigned char *zone = *(unsigned char *volatile *)(p + 0x108);
        p = zone ? zone : *(unsigned char *volatile *)(p + 0x100);
    }
    if (p) {
        unsigned klass;
        r.runtime = *(volatile uint64_t *)(p + 8);
        r.key = r.runtime ? world_identity_key(r.runtime, &klass) : 0;
    }
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    r.mover = tls && tls[0] && *(volatile uint32_t *)((unsigned char *)tls[0] + 0x314) != 0 ? 1
              : GetCurrentThreadId() == ui_thread                                           ? 2
                                                                                            : 3;
    LONG64 index = InterlockedIncrement64(&rc_pick_rows) - 1;
    rc_pick_ring[(uint64_t)index % RC_PICK_ROWS] = r;
}
static void rc_pick_note_pos(uint32_t site, void *object, unsigned kind, int two, const float *pos) {
    rc_pick_note_full(site, object, kind, two, pos, NULL);
}
static void rc_pick_note(uint32_t site, void *object, unsigned kind, int two) {
    rc_pick_note_full(site, object, kind, two, NULL, NULL);
}
/* A row with two counters (activation: +0x1d0 before/after, +0x228; collection: the count). */
static void rc_pick_note_ab(uint32_t site, void *object, unsigned kind, int two, uint32_t a, uint32_t b,
                            uint32_t pend) {
    const uint32_t ab[3] = {a, b, pend};
    rc_pick_note_full(site, object, kind, two, NULL, ab);
}
#endif
