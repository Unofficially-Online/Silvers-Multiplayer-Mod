/* Warp RNG, part: watch rows of the step trace's ships (diagnostic). */

/* At the gate poster's construction, on its thread at its time, with GetTransformRelativeTo pinned: the
 * positions of wr_frame_t.rel. These calls only read: the poster has just made the same request. */
static void wr_frame_rel(wr_frame_t *f) {
    unsigned char *ship = (unsigned char *)wr_regs[0], *gate = (unsigned char *)wr_regs[1], *sp = NULL,
                  *gp = NULL, *sg = NULL, *gg = NULL;
    if (wr_mode != WR_OBSERVE || !wr_gtrt_ok || !ship || !gate) {
        return;
    }
    {
        uint64_t runtime = 0, key = 0;
        unsigned klass = WORLD_KEY_NONE; /* only the step trace's listed ship */
        if (!read_local(ship + 8, &runtime, 8) || !runtime || !(key = world_identity_key(runtime, &klass)) ||
            klass != WORLD_KEY_SAVED || !st_key_watched(key)) {
            return;
        }
    }
    double t = 0;
    WR_NOW(&t);
    wr_gtrt_fn g = wr_gtrt_override ? wr_gtrt_override : (wr_gtrt_fn)(void *)(WR_GTRT_ADDR);
    if (read_local(ship + WR_PARENT, &sp, 8) && sp) {
        read_local(sp + WR_PARENT, &sg, 8);
    }
    if (read_local(gate + WR_PARENT, &gp, 8) && gp) {
        read_local(gp + WR_PARENT, &gg, 8);
    }
    unsigned char *const pair[WR_RELS][2] = {{ship, gate}, {ship, sp}, {gate, gp}, {ship, sg}, {gate, gg}};
    unsigned char *const who[6] = {ship, gate, sp, gp, sg, gg};
    for (unsigned i = 0; i < 6; i++) {
        if (who[i]) {
            read_local(who[i] + 8, &f->ids[i], 8);
        }
    }
    for (unsigned i = 0; i < WR_RELS; i++) {
        if (!pair[i][0] || !pair[i][1]) {
            continue;
        }
        unsigned char out[0x40] __attribute__((aligned(16)));
        memset(out, 0, sizeof(out));
        g(pair[i][0], out, t, pair[i][1], 0);
        memcpy(f->rel[i], out, 16);
        f->rel_mask |= 1u << i;
    }
}

/* The gate poster's construction, with the step trace's list in use: the bytes below the transform, keyed by
 * the event like the poster note. Only a watched listener's dispatch takes it (wr_watch_note). */
static void wr_frame_note(const void *event, const unsigned char *transform) {
    if (!event || !transform || !wr_frame_ok || !InterlockedCompareExchange(&wr_active, 0, 0) ||
        !st_watching()) {
        return;
    }
    wr_frame_t f;
    memset(&f, 0, sizeof(f));
    f.event = (uintptr_t)event;
    f.tick = stats.issued;
    if (!read_local(transform - WR_FRAME_BYTES, f.bytes, WR_FRAME_BYTES)) {
        return;
    }
    wr_frame_rel(&f);
    unsigned slot = wr_poster_slot(event) & (WR_FRAMES - 1u);
    AcquireSRWLockExclusive(&wr_poster_lock);
    wr_frames[slot] = f;
    ReleaseSRWLockExclusive(&wr_poster_lock);
    InterlockedIncrement64(&wr_framed);
}

static int wr_take_frame(const void *event, wr_frame_t *out) {
    if (!event) {
        return 0;
    }
    unsigned slot = wr_poster_slot(event) & (WR_FRAMES - 1u);
    int found = 0;
    AcquireSRWLockExclusive(&wr_poster_lock);
    if (wr_frames[slot].event == (uintptr_t)event) {
        *out = wr_frames[slot];
        memset(&wr_frames[slot], 0, sizeof(wr_frames[slot]));
        found = 1;
    }
    ReleaseSRWLockExclusive(&wr_poster_lock);
    return found;
}

/* 'observe' only, GetTransformRelativeTo pinned: the listener's transform relative to its parent and
 * its grandparent at the event's time, before the dispatch moves it. That time is the poster's: this only
 * reads. */
static void wr_watch_own(wr_watch_t *m, void *listener, double time) {
    if (wr_mode != WR_OBSERVE || !wr_gtrt_ok || !listener) {
        return;
    }
    wr_gtrt_fn g = wr_gtrt_override ? wr_gtrt_override : (wr_gtrt_fn)(void *)(WR_GTRT_ADDR);
    unsigned char *parent = NULL, *grand = NULL, out[0x40] __attribute__((aligned(16)));
    if (!read_local((unsigned char *)listener + WR_PARENT, &parent, 8) || !parent) {
        return;
    }
    read_local(parent + 8, &m->parent, 8);
    memset(out, 0, sizeof(out));
    g(listener, out, time, parent, 0);
    memcpy(m->own, out, 0x40);
    m->has_own = 1;
    if (!read_local(parent + WR_PARENT, &grand, 8) || !grand) {
        return;
    }
    read_local(grand + 8, &m->grand, 8);
    memset(out, 0, sizeof(out));
    g(listener, out, time, grand, 0);
    memcpy(m->up, out, 0x40);
    m->has_up = 1;
}

/* A watched listener's warp, before the dispatch: the event's transform, the record and what it points at. */
static void wr_watch_note(const void *event, const unsigned char *record, uint64_t key, uint64_t space,
                          uint64_t target, uint32_t ordinal, unsigned klass, void *listener, double time) {
    LONG64 w = InterlockedIncrement64(&wr_watches) - 1;
    wr_watch_t *m = &wr_watch_ring[(uint64_t)w % WR_WATCH_RING];
    memset(m, 0, sizeof(*m));
    const unsigned char *transform = NULL, *pointed = NULL;
    if (event && x4_warp_event_read_transform_at((const unsigned char *)event, &transform, 8) && transform) {
        m->has_transform = (uint8_t)(read_local(transform, m->transform, 0x40) != 0);
    }
    if (record) {
        m->has_record = (uint8_t)(read_local(record, m->record, 0x40) != 0);
        if (read_local(record + 0x30, &pointed, 8) && pointed) {
            m->has_pointed = (uint8_t)(read_local(pointed, m->pointed, 16) != 0);
        }
    }
    {
        wr_frame_t f;
        if (wr_take_frame(event, &f)) {
            memcpy(m->frame, f.bytes, WR_FRAME_BYTES);
            m->has_frame = 1;
            memcpy(m->rel, f.rel, sizeof(m->rel));
            m->rel_mask = f.rel_mask;
            memcpy(m->ids, f.ids, sizeof(m->ids));
        }
    }
    wr_watch_own(m, listener, time);
    wr_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.key = key;
    r.space = space;
    r.zone = target;
    r.ordinal = ordinal;
    r.klass = (uint8_t)klass;
    r.kind = WR_ROW_WATCH;
    r.watch = (uint32_t)((uint64_t)w % WR_WATCH_RING);
    LONG64 index = InterlockedIncrement64(&wr_rows) - 1;
    wr_ring[(uint64_t)index % WR_RING] = r;
}
