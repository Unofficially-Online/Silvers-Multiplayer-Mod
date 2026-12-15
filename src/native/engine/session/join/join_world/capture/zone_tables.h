#ifndef X4MP_RUST_JOIN_WORLD
/* Join world part: RESV and ZREF: the zones' space reservations and the zone reference table. Included by
 * session/join/join_world.h only. */

/* ---- RESV: the zones' space reservations ---- */

/* Zone::GetSafePos adds every space reservation's stored box. The session computed the boxes when the ships
 * reserved; the joiner's load imports each reservation with a zeroed box, identity rows and expiry -1,
 * refilled from its own state, so safe positions came out a few ulps apart. The capture takes every zone's
 * reservation tree, by the zone's and the owner's portable IDs and the index: the box raw and the expiry.
 * With native_gate_join_resv (a join default) the admission writes the session's where they differ. Counted
 * in the JOIN status row (resv=). */
#define JOIN_RESV_TREE 0x3b0u
#define JOIN_RESV_BEGIN 0x3d0u
#define JOIN_RESV_COUNT 0x3d8u
#define JOIN_RESV_OWNER 0x20u
#define JOIN_RESV_INDEX 0x28u
#define JOIN_RESV_BOX 0x30u
#define JOIN_RESV_EXPIRY 0xa0u
#define JOIN_RESV_MAX 100000u
/* in Rust: session/join/join_world/state.rs */
static int join_resv_on;
static uint64_t join_resv_written, join_resv_equal, join_resv_missing, join_resv_extra;
/* in Rust: session/join/join_world/zone_tables.rs */
static int join_resv_zone(unsigned char *o) {
    uintptr_t vt = 0;
    return o && join_read(o, &vt, 8) && vt == (uintptr_t)X4P(JOIN_ZONE_VTABLE);
}
/* The in-order successor in an X4 tree, as X4's own walk takes it; NULL on a read failure. */
static unsigned char *join_resv_next(unsigned char *node) {
    unsigned char *r = NULL;
    if (!join_read(node + 0x10, &r, 8)) {
        return NULL;
    }
    if (r) {
        for (unsigned d = 0; d < 128u; d++) {
            unsigned char *l = NULL;
            if (!join_read(r + 8, &l, 8)) {
                return NULL;
            }
            if (!l) {
                return r;
            }
            r = l;
        }
        return NULL;
    }
    unsigned char *q = node, *p = NULL;
    for (unsigned d = 0; d < 128u; d++) {
        unsigned char *pl = NULL;
        if (!join_read(q, &p, 8) || !p || !join_read(p + 8, &pl, 8)) {
            return NULL;
        }
        if (pl == q) {
            return p;
        }
        q = p;
    }
    return NULL;
}
/* Each node of a zone's tree in order; visit returns 0 to stop. The node count, or -1 on a broken walk. */
static long join_resv_walk(unsigned char *zone, int (*visit)(unsigned char *, void *), void *ctx) {
    unsigned char *header = zone + JOIN_RESV_TREE, *node = NULL;
    uint64_t count = 0;
    long seen = 0;
    if (!join_read(zone + JOIN_RESV_BEGIN, &node, 8) || !join_read(zone + JOIN_RESV_COUNT, &count, 8) ||
        count > JOIN_RESV_MAX) {
        return -1;
    }
    while (node && node != header) {
        if ((uint64_t)seen >= count) {
            return -1;
        }
        ++seen;
        if (visit && !visit(node, ctx)) {
            return seen;
        }
        node = join_resv_next(node);
    }
    return node == header && (uint64_t)seen == count ? seen : -1;
}
typedef struct {
    join_tables *t;
    uint64_t zone;
    uint32_t *cap;
    int failed;
} join_resv_capture_ctx;
static int join_resv_capture_visit(unsigned char *node, void *p) {
    join_resv_capture_ctx *c = (join_resv_capture_ctx *)p;
    uint64_t owner = 0;
    unsigned klass = 0;
    join_resv_rec r;
    memset(&r, 0, sizeof(r));
    if (!join_read(node + JOIN_RESV_OWNER, &owner, 8) || !join_read(node + JOIN_RESV_INDEX, &r.index, 8) ||
        !join_read(node + JOIN_RESV_BOX, r.box, JOIN_RESV_BOX_BYTES) ||
        !join_read(node + JOIN_RESV_EXPIRY, &r.expiry, 8)) {
        return 1;
    }
    r.zone = c->zone;
    r.owner = join_key(owner, &klass);
    if (!r.owner) {
        return 1;
    }
    if (!JOIN_PUSH(c->t->resv, c->t->nresv, *c->cap, r)) {
        c->failed = 1;
        return 0;
    }
    return 1;
}
static int join_resv_cmp(const void *a, const void *b) {
    const join_resv_rec *x = a, *y = b;
    if (x->zone != y->zone) {
        return x->zone < y->zone ? -1 : 1;
    }
    if (x->owner != y->owner) {
        return x->owner < y->owner ? -1 : 1;
    }
    return x->index < y->index ? -1 : x->index > y->index;
}
static void join_capture_resv(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        if (!t->ids[i].portable) {
            continue;
        }
        unsigned char *o = join_object(t->ids[i].runtime);
        if (!join_resv_zone(o)) {
            continue;
        }
        join_resv_capture_ctx c = {t, t->ids[i].portable, &cap, 0};
        (void)join_resv_walk(o, join_resv_capture_visit, &c);
        if (c.failed) {
            return;
        }
    }
    if (t->nresv > 1) {
        qsort(t->resv, t->nresv, sizeof(*t->resv), join_resv_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nresv; i++) {
            if (k && !join_resv_cmp(&t->resv[k - 1], &t->resv[i])) {
                continue;
            }
            t->resv[k++] = t->resv[i];
        }
        t->nresv = k;
    }
}
typedef struct {
    uint64_t owner, index;
    unsigned char *hit;
} join_resv_find_ctx;
static int join_resv_find_visit(unsigned char *node, void *p) {
    join_resv_find_ctx *c = (join_resv_find_ctx *)p;
    uint64_t owner = 0, index = 0;
    if (join_read(node + JOIN_RESV_OWNER, &owner, 8) && join_read(node + JOIN_RESV_INDEX, &index, 8) &&
        owner == c->owner && index == c->index) {
        c->hit = node;
        return 0;
    }
    return 1;
}
static void join_admit_resv(const join_tables *s, const join_tables *mine) {
    join_resv_written = join_resv_equal = join_resv_missing = join_resv_extra = 0;
    if (!join_resv_on) {
        return;
    }
    uint64_t matched = 0, nodes = 0;
    for (uint32_t i = 0; i < s->nresv; i++) {
        const join_resv_rec *r = &s->resv[i];
        unsigned char *zone = join_object(join_runtime_of(mine, r->zone));
        join_resv_find_ctx c = {join_runtime_of(mine, r->owner), r->index, NULL};
        if (c.owner && join_resv_zone(zone)) {
            (void)join_resv_walk(zone, join_resv_find_visit, &c);
        }
        if (!c.hit) {
            ++join_resv_missing;
            continue;
        }
        ++matched;
        int changed = join_poke((uintptr_t)(c.hit + JOIN_RESV_BOX), r->box, JOIN_RESV_BOX_BYTES);
        changed |= join_poke((uintptr_t)(c.hit + JOIN_RESV_EXPIRY), &r->expiry, 8);
        if (changed) {
            ++join_resv_written;
        } else {
            ++join_resv_equal;
        }
    }
    for (uint32_t i = 0; i < mine->nids; i++) {
        unsigned char *o = mine->ids[i].portable ? join_object(mine->ids[i].runtime) : NULL;
        if (!join_resv_zone(o)) {
            continue;
        }
        const long n = join_resv_walk(o, NULL, NULL);
        if (n > 0) {
            nodes += (uint64_t)n;
        }
    }
    join_resv_extra = nodes > matched ? nodes - matched : 0;
}

/* ---- ZREF: the zone reference table ---- */

/* A temporary zone's kill check keeps an empty zone while the zone reference table holds a count for it, or a
 * recent time. The table is one tree per process under X4's lock, and no save holds it: a load builds its
 * own, stamped with the load's time. The session then kept empty temporary zones the joiner removed. The
 * capture takes every entry of a zone with a session key: count and time. With native_gate_join_zref (a join
 * default) the admission makes an entry the joiner lacks with X4's own call, then gives each entry the
 * session's time, and the session's count when that is the higher one. A count is never lowered: it stands
 * for holders that keep a plain pointer to the zone. An entry no record names stays the joiner's own. Counted
 * in the JOIN status row (zref=). */
#define JOIN_ZREF_HEAD 0x2f5e400u
#define JOIN_ZREF_LOCK 0x3949be8u
#define JOIN_ZREF_ENTER 0x1bc1408u /* import cells of EnterCriticalSection and LeaveCriticalSection */
#define JOIN_ZREF_LEAVE 0x1bc1410u
#define JOIN_ZREF_ADD 0x843810u
#define JOIN_ZREF_BEGIN 0x20u
#define JOIN_ZREF_SIZE 0x28u
#define JOIN_ZREF_KEY 0x20u
#define JOIN_ZREF_COUNT 0x28u
#define JOIN_ZREF_TIME 0x30u
#define JOIN_ZREF_MAX 1000000u
/* the C twin's only */
static int join_u64_cmp(const void *a, const void *b); /* below */
/* in Rust: session/join/join_world/state.rs */
static int join_zref_on;
static uint64_t join_zref_written, join_zref_equal, join_zref_made, join_zref_missing, join_zref_extra,
        join_zref_higher;
static unsigned char *join_zref_head_test; /* tests: the table's header */
/* in Rust: session/join/join_world/zone_tables.rs */
static unsigned char *join_zref_head(void) {
    return join_zref_head_test ? join_zref_head_test : X4P(JOIN_ZREF_HEAD);
}
/* in Rust: native_calls.rs */
static void join_zref_lock_native(int enter) {
    void (*fn)(void *) = NULL;
#ifdef JW_PLANT_R10_LOCK
    enter = !enter;
#endif
    if (join_read(X4P((enter ? JOIN_ZREF_ENTER : JOIN_ZREF_LEAVE)), &fn, 8) && fn) {
        fn(X4P(JOIN_ZREF_LOCK));
    }
}
static void join_zref_add_native(unsigned char *zone) {
    ((void (*)(void *, unsigned char))(void *)(X4P(JOIN_ZREF_ADD)))(zone, 0);
}
typedef void (*join_zref_lock_fn)(int);
#endif
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/state.rs */
static join_zref_lock_fn join_zref_lock = join_zref_lock_native; /* tests replace both */
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD
typedef void (*join_zref_add_fn)(unsigned char *);
#endif
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/state.rs */
static join_zref_add_fn join_zref_add = join_zref_add_native;
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/zone_tables.rs */
/* Each entry in order; visit returns 0 to stop. The entry count, or -1 on a broken walk. The lock is the
 * caller's. */
static long join_zref_walk(int (*visit)(unsigned char *, void *), void *ctx) {
    unsigned char *header = join_zref_head(), *node = NULL;
    uint64_t count = 0;
    long seen = 0;
    if (!join_read(header + JOIN_ZREF_BEGIN, &node, 8) || !join_read(header + JOIN_ZREF_SIZE, &count, 8) ||
        count > JOIN_ZREF_MAX) {
        return -1;
    }
    if (!count) {
        return 0;
    }
    while (node && node != header) {
        if ((uint64_t)seen >= count) {
            return -1;
        }
        ++seen;
        if (visit && !visit(node, ctx)) {
            return seen;
        }
        node = join_resv_next(node);
    }
    return node == header && (uint64_t)seen == count ? seen : -1;
}
/* The entry of a zone's runtime ID, found as X4 finds it; NULL when it has none. */
static unsigned char *join_zref_find(uint64_t runtime) {
    unsigned char *header = join_zref_head(), *at = NULL, *best = header;
    uint64_t key = 0;
    if (!runtime || !join_read(header + 8, &at, 8)) {
        return NULL;
    }
    for (unsigned d = 0; at && d < 128u; d++) {
        unsigned char *next = NULL;
        if (!join_read(at + JOIN_ZREF_KEY, &key, 8)) {
            return NULL;
        }
        if (key < runtime) {
            if (!join_read(at + 0x10, &next, 8)) {
                return NULL;
            }
        } else {
            best = at;
            if (!join_read(at + 8, &next, 8)) {
                return NULL;
            }
        }
        at = next;
    }
    return best != header && join_read(best + JOIN_ZREF_KEY, &key, 8) && key == runtime ? best : NULL;
}
typedef struct {
    join_tables *t;
    uint32_t *cap;
    int failed;
} join_zref_capture_ctx;
static int join_zref_capture_visit(unsigned char *node, void *p) {
    join_zref_capture_ctx *c = (join_zref_capture_ctx *)p;
    uint64_t runtime = 0;
    join_zref_rec r;
    memset(&r, 0, sizeof(r));
    if (!join_read(node + JOIN_ZREF_KEY, &runtime, 8) || !join_read(node + JOIN_ZREF_COUNT, &r.count, 4) ||
        !join_read(node + JOIN_ZREF_TIME, &r.time, 8)) {
        return 1;
    }
    r.zone = join_nav_key(runtime);
    if (!r.zone) {
        return 1; /* no session key: not a zone every client names the same way */
    }
    if (!JOIN_PUSH(c->t->zref, c->t->nzref, *c->cap, r)) {
        c->failed = 1;
        return 0;
    }
    return 1;
}
static int join_zref_cmp(const void *a, const void *b) {
    const join_zref_rec *x = a, *y = b;
    return x->zone < y->zone ? -1 : x->zone > y->zone;
}
static void join_capture_zref(join_tables *t) {
    uint32_t cap = 0;
    join_zref_capture_ctx c = {t, &cap, 0};
    join_zref_lock(1);
    (void)join_zref_walk(join_zref_capture_visit, &c);
    join_zref_lock(0);
    if (t->nzref > 1) {
        qsort(t->zref, t->nzref, sizeof(*t->zref), join_zref_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nzref; i++) {
            if (k && t->zref[k - 1].zone == t->zref[i].zone) {
                continue;
            }
            t->zref[k++] = t->zref[i];
        }
        t->nzref = k;
    }
}
typedef struct {
    const uint64_t *kept;
    uint32_t nkept;
} join_zref_clear_ctx;
static int join_zref_clear_visit(unsigned char *node, void *p) {
    const join_zref_clear_ctx *c = (const join_zref_clear_ctx *)p;
    uint64_t runtime = 0;
    if (!join_read(node + JOIN_ZREF_KEY, &runtime, 8)) {
        return 1;
    }
    if (c->nkept && bsearch(&runtime, c->kept, c->nkept, 8, join_u64_cmp)) {
        return 1;
    }
    ++join_zref_extra; /* the joiner's own: left as it is */
    return 1;
}
static void join_admit_zref(const join_tables *s, const join_tables *mine) {
    join_zref_written = join_zref_equal = join_zref_made = join_zref_missing = join_zref_extra =
            join_zref_higher = 0;
    if (!join_zref_on || !s->nzref) {
        return; /* a package without the table: the joiner keeps its own */
    }
    uint64_t *kept = malloc((size_t)s->nzref * 8u);
    uint32_t nkept = 0;
    if (!kept) {
        return;
    }
    join_zref_lock(1); /* a critical section: X4's own add below enters it again on this thread */
    for (uint32_t i = 0; i < s->nzref; i++) {
        const join_zref_rec *r = &s->zref[i];
        const uint64_t runtime = join_runtime_of(mine, r->zone);
        unsigned char *zone = join_object(runtime);
        if (!zone) {
            ++join_zref_missing;
            continue;
        }
        unsigned char *node = join_zref_find(runtime);
        int32_t count = r->count, own = 0;
        if (!node) {
            join_zref_add(zone);
            node = join_zref_find(runtime);
            if (!node) {
                ++join_zref_missing;
                continue;
            }
            ++join_zref_made; /* its count is our own call's, not a holder's: the session's replaces it */
        } else if (join_read(node + JOIN_ZREF_COUNT, &own, 4) && own > count) {
            count = own;
            ++join_zref_higher;
        }
        int changed = join_poke((uintptr_t)(node + JOIN_ZREF_COUNT), &count, 4);
        changed |= join_poke((uintptr_t)(node + JOIN_ZREF_TIME), &r->time, 8);
        if (changed) {
            ++join_zref_written;
        } else {
            ++join_zref_equal;
        }
        kept[nkept++] = runtime;
    }
    if (nkept > 1) {
        qsort(kept, nkept, 8, join_u64_cmp);
    }
    {
        join_zref_clear_ctx c = {kept, nkept};
        (void)join_zref_walk(join_zref_clear_visit, &c);
    }
    join_zref_lock(0);
    free(kept);
}
#endif /* X4MP_RUST_JOIN_WORLD */
