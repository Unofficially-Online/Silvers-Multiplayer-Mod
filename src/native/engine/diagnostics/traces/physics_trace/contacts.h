/* Physics trace, part: the two contact callbacks. */

/* ---- Contact callbacks ---- */

/* One contact callback (Jolt's body1, body2, manifold, settings). */
static int ptrace_contact_read(const unsigned char *a, const unsigned char *b, const unsigned char *manifold,
                               ptrace_contact_row *c) {
    unsigned char head[0x34];
    uint32_t count2 = 0, points[2][PTRACE_POINTS][4];
    const unsigned char *bodies[2] = {a, b};
    for (unsigned s = 0; s < 2; s++) {
        ptrace_identity(bodies[s], &c->id[s]);
        if (!created_read(bodies[s] + 0x70, &c->body_id[s], 4) ||
            !created_read(bodies[s] + 0x78, &c->motion[s], 1)) {
            return 0;
        }
    }
    if (!created_read(manifold, head, sizeof(head))) {
        return 0;
    }
    memcpy(c->base, head, 12);
    memcpy(c->normal, head + 0x10, 12);
    memcpy(&c->depth, head + 0x20, 4);
    memcpy(c->sub, head + 0x24, 8);
    memcpy(&c->count, head + 0x30, 4);
    if (c->count > PTRACE_POINTS || !created_read(manifold + 0x440, &count2, 4) || count2 != c->count ||
        (c->count && (!created_read(manifold + 0x40, points[0], (size_t)c->count * 16) ||
                      !created_read(manifold + 0x450, points[1], (size_t)c->count * 16)))) {
        return 0;
    }
    uint64_t h = 0x50545241434f4e54ULL;
    for (unsigned s = 0; s < 2; s++) {
        for (unsigned i = 0; i < c->count; i++) {
            uint64_t w[2] = {(uint64_t)points[s][i][0] | (uint64_t)points[s][i][1] << 32, points[s][i][2]};
            h = ptrace_fold(h, w, 2);
        }
    }
    c->points = h;
    return 1;
}
/* A portable order of two identities: the contact row's flip. */
static int ptrace_order(const ptrace_id *x, const ptrace_id *y) {
    if (x->klass != y->klass) {
        return x->klass < y->klass ? -1 : 1;
    }
    if (x->key != y->key) {
        return x->key < y->key ? -1 : 1;
    }
    return x->which < y->which ? -1 : x->which > y->which;
}
/* A callback inside a step: hashed into the set and the ordered digest; a row for a created or saved side. */
static void ptrace_contact(ptrace_listener_fn original, unsigned added, void *self, void *a, void *b,
                           void *manifold, void *settings) {
    if (!ptrace_installed || !stats.active || boot_phase != 3) {
        original(self, a, b, manifold, settings);
        return;
    }
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&ptrace_foreign);
        original(self, a, b, manifold, settings);
        return;
    }
    if (!ptrace_cur.in_step) {
        ++ptrace_stray;
        original(self, a, b, manifold, settings);
        return;
    }
    ptrace_step_row *r = &ptrace_cur.row;
    ptrace_contact_row c;
    memset(&c, 0, sizeof(c));
    int ok = ptrace_contact_read(a, b, manifold, &c);
    original(self, a, b, manifold, settings);
    ++ptrace_contacts;
    ++r->contacts;
    if (!ok || !created_read(settings, c.settings, sizeof(c.settings))) {
        ptrace_fail("contact");
        return;
    }
    if (!c.id[0].key && !c.id[1].key) {
        ++r->clocal;
        return;
    }
    c.tick = r->tick;
    c.step = r->step;
    c.ord = r->contacts;
    c.added = (uint8_t)added;
    c.flip = ptrace_order(&c.id[0], &c.id[1]) > 0;
    c.settings[6] &= 0xffu;
    c.sensor = (uint8_t)c.settings[6]; /* mIsSensor; the three bytes after it are padding */
    uint64_t w[16] = {(uint64_t)c.id[0].klass | (uint64_t)c.id[0].which << 8 | (uint64_t)c.id[1].klass << 16 |
                              (uint64_t)c.id[1].which << 24 | (uint64_t)added << 32,
                      c.id[0].key,
                      c.id[1].key,
                      (uint64_t)c.sub[0] | (uint64_t)c.sub[1] << 32,
                      (uint64_t)c.base[0] | (uint64_t)c.base[1] << 32,
                      (uint64_t)c.base[2] | (uint64_t)c.normal[0] << 32,
                      (uint64_t)c.normal[1] | (uint64_t)c.normal[2] << 32,
                      (uint64_t)c.depth | (uint64_t)c.count << 32,
                      c.points};
    unsigned n = 9 + (unsigned)ptrace_pack(c.settings, 7, w + 9);
    uint64_t h = ptrace_fold(0x5054524143524543ULL, w, n);
    r->cset += lockstep_mix(h);
    r->corder = lockstep_mix(r->corder ^ h);
    ++r->ckeyed;
    r->flips += c.flip;
    r->sensors += c.sensor != 0;
    const int created = c.id[0].klass == WORLD_KEY_CREATED || c.id[1].klass == WORLD_KEY_CREATED;
    if (created) {
        r->ccset += lockstep_mix(h);
        ++r->ccreated;
    }
    if ((!created && !ptrace_saved_rows) || r->tick > ptrace_row_ticks || r->tick < ptrace_row_from) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&ptrace_contact_rows) - 1;
    ptrace_contact_ring[(uint64_t)index % PTRACE_CONTACT_RING] = c;
}
static void ptrace_added(void *self, void *a, void *b, void *manifold, void *settings) {
    ptrace_contact((ptrace_listener_fn)(void *)(X4P(PTRACE_ADDED)), 1, self, a, b, manifold, settings);
}
static void ptrace_persisted(void *self, void *a, void *b, void *manifold, void *settings) {
    ptrace_contact((ptrace_listener_fn)(void *)(X4P(PTRACE_PERSISTED)), 0, self, a, b, manifold, settings);
}
