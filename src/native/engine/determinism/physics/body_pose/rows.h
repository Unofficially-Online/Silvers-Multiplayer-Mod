/* Body pose, part: the row ring. A differing call, a call off the MoveWorker and a greeting site's
 * near call each get a row, at most BPOSE_ROWS_PER_TICK per tick. */

static int bpose_on(void) {
    return InterlockedCompareExchange(&bpose_active, 0, 0) != 0;
}
static uint32_t bpose_ctrl_vt(const unsigned char *component) {
    unsigned char *controller = NULL;
    uintptr_t vt = 0;
    if (!component || !read_local(component + PTF_CONTROLLER, &controller, 8) || !controller ||
        !read_local(controller, &vt, 8)) {
        return 0;
    }
    const unsigned char *v = (const unsigned char *)pslot_canonical_vtable(vt);
    return v >= image && v < X4P(0x6fa9000) ? (uint32_t)(X4R(v)) : 0xffffffffu;
}
static void bpose_row(unsigned site, unsigned kind, const unsigned char *a, const unsigned char *b,
                      double time, const float *sim, const float *native) {
    if (!bpose_ring) {
        return;
    }
    if (InterlockedIncrement64(&bpose_tick_rows) > (LONG64)BPOSE_ROWS_PER_TICK) {
        InterlockedIncrement64(&bpose_dropped);
        return;
    }
    LONG64 index = InterlockedIncrement64(&bpose_rows) - 1;
    bpose_row_t *r = &bpose_ring[(uint64_t)index % BPOSE_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->kind = kind;
    r->site = site;
    r->a = ptf_ref(a);
    r->b = ptf_ref(b);
    r->ctrl_vt = bpose_ctrl_vt(a);
    r->time = time;
    if (sim) {
        memcpy(r->sim, sim, sizeof(r->sim));
    } else {
        memset(r->sim, 0, sizeof(r->sim));
    }
    memcpy(r->native, native, sizeof(r->native));
    InterlockedExchange64(&r->ready, index + 1);
}
/* A greeting site's answer within BPOSE_NEAR (the translation row): its call gets a row with both answers. */
static int bpose_near(const float *m) {
    return m[0] * m[0] + m[1] * m[1] + m[2] * m[2] < BPOSE_NEAR * BPOSE_NEAR;
}
/* The npc site: the other's published active bit (the bank the stock test reads) against its live byte;
 * 1 when they disagree. */
static int bpose_active_disagree(const unsigned char *other, const unsigned char *tls) {
    uint32_t moveworker = 0, bank = 0, word = 0;
    unsigned char live = 0;
    if (!other || !tls || !read_local(tls + PTF_TLS_VIEW, &moveworker, 4) ||
        !read_local(X4P(moveworker ? BPOSE_VIEW_MOVEWORKER : BPOSE_VIEW_FRAME), &bank, 4) || bank > 1u ||
        !read_local(other + BPOSE_VIEW_WORD + (size_t)bank * 0x80u, &word, 4) ||
        !read_local(other + BPOSE_LIVE_ACTIVE, &live, 1)) {
        return 0;
    }
    return !(word & 0x10000u) != !live;
}
