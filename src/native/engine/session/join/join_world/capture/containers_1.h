#ifndef X4MP_RUST_JOIN_WORLD
/* Join world part: ACCT, KIDS and DOOR: containers' accounts, the order of children, dock doors. Included by
 * session/join/join_world.h only. */

/* ---- ACCT: the containers' accounts ---- */

/* A ship or build storage the game makes while it runs takes its faction's account; a loaded one that does
 * not own its account gets the default handle. The trade code makes a deal's money virtual when both sides
 * share an account, so a miner made during the session was paid on the session and not on the joiner, and
 * budgets and trade searches parted. The saver records the handle of every container that is not on the
 * default and does not own its account. With native_gate_join_acct (a join default) the joiner's container
 * takes it where the handle names an account of its own table. Counted in the JOIN status row (acct=). */
#define JOIN_ACCT_HANDLE 0x700u
#define JOIN_ACCT_OWNED 0x708u
#define JOIN_ACCT_TABLE 0x6cf1760u
#define JOIN_ACCT_RESOLVE 0x3178a0u
/* in Rust: session/join/join_world/state.rs */
static int join_acct_on;
static uint64_t join_acct_written, join_acct_equal, join_acct_missing, join_acct_unknown;
/* Does the handle name an account of this client's table? The same test as X4's own resolve
 * (JOIN_ACCT_RESOLVE). */
static int join_acct_known_native(uint64_t handle) {
    unsigned char *table = NULL, *block = NULL, *entry = NULL;
    uint32_t index = (uint32_t)handle & 0x3ffffu, used = 0, gens = 0;
    if (!index || !join_read(X4P(JOIN_ACCT_TABLE), &table, 8) || !table) {
        return 0;
    }
    --index;
    if ((index >> 15) >= 8u || !join_read(table + 0x58u + 8u * (index >> 15), &block, 8) || !block) {
        return 0;
    }
    index &= 0x7fffu;
    unsigned char *group = block + 0x20u * (index / 3u);
    unsigned e = index % 3u;
    if (!join_read(group + 8u * e, &entry, 8) || !join_read(group + 0x1cu, &used, 4) ||
        !join_read(group + 0x18u + 4u * (e >> 1), &gens, 4)) {
        return 0;
    }
    if (!entry || !((used >> (4u * e + 0x10u)) & 1u)) {
        return 0;
    }
    return (uint16_t)(gens >> ((e & 1u) << 4)) == (uint16_t)((handle >> 18) & 0x1fffu);
}
/* in Rust: session/join/join_world/state.rs */
static int (*join_acct_known)(uint64_t) = join_acct_known_native; /* tests replace it */
static int join_acct_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_acct_rec *)a)->portable, y = ((const join_acct_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_acct(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, owned = 0;
        uint32_t kind;
        join_acct_rec r;
        if (!join_need_is(o, &kind)) {
            continue;
        }
        memset(&r, 0, sizeof(r));
#ifdef JW_PLANT_ACCTKEY
        r.portable = t->ids[i].portable ^ 1u;
#else
        r.portable = t->ids[i].portable;
#endif
        if (!join_read(o + JOIN_ACCT_HANDLE, &r.account, 8) || !join_read(o + JOIN_ACCT_OWNED, &owned, 1) ||
            owned || r.account < 2u) {
            continue;
        }
        if (!JOIN_PUSH(t->acct, t->nacct, cap, r)) {
            return;
        }
    }
    if (t->nacct > 1) {
        qsort(t->acct, t->nacct, sizeof(*t->acct), join_acct_cmp);
    }
    uint32_t n = 0; /* each container once */
    for (uint32_t i = 0; i < t->nacct; i++) {
        if (!n || t->acct[n - 1].portable != t->acct[i].portable) {
            t->acct[n++] = t->acct[i];
        }
    }
    t->nacct = n;
}
static void join_admit_acct(const join_tables *s, const join_tables *mine) {
    join_acct_written = join_acct_equal = join_acct_missing = join_acct_unknown = 0;
    if (!join_acct_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nacct; i++) {
        const join_acct_rec *r = &s->acct[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable)), owned = 0;
        uint32_t kind;
        uint64_t have = 0;
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_ACCT_HANDLE, &have, 8) ||
            !join_read(o + JOIN_ACCT_OWNED, &owned, 1) || owned) {
            ++join_acct_missing;
            continue;
        }
        if (have == r->account) {
            ++join_acct_equal;
            continue;
        }
        if (!join_acct_known(r->account)) {
            ++join_acct_unknown;
            continue;
        }
#ifdef JW_PLANT_ACCTWRITE
        memset(o + JOIN_ACCT_HANDLE, 0, 8);
#else
        memcpy(o + JOIN_ACCT_HANDLE, &r->account, 8);
#endif
        ++join_acct_written;
    }
}

/* ---- KIDS: the order of an object's children ---- */

/* An object keeps its children by class in buckets, in the order they were attached. A ship the game builds
 * while it runs attaches its parts in the build's order, the same ship loaded from a save in the save's
 * order. Stock scripts read the order: a fighter fires missiles only when its last weapon is a torpedo
 * launcher. The saver records the order of every bucket of two or more children where the parent or a child
 * is the session's. With native_gate_join_kids (a join default) the joiner, holding the same children in the
 * bucket, writes the session's order there and in the object's two lists of all children. Counted in the JOIN
 * status row (kids=). */
#define JOIN_KIDS_TABLE 0xa8u
#define JOIN_KIDS_LIST_A 0xf0u
#define JOIN_KIDS_LIST_B 0x170u
#define JOIN_KIDS_MAX 64u
#define JOIN_KIDS_BUCKETS 128u
#define JOIN_KIDS_LIST_MAX 2048u
/* in Rust: session/join/join_world/state.rs */
static int join_kids_on;
static uint64_t join_kids_written, join_kids_equal, join_kids_apart, join_kids_missing;
/* An object's buckets: their number and *begin; 0 none or unreadable. */
static uint32_t join_kids_buckets(unsigned char *o, unsigned char **begin) {
    unsigned char *table = NULL, *end = NULL;
    *begin = NULL;
    if (!o || !join_read(o + JOIN_KIDS_TABLE, &table, 8) || !table || !join_read(table + 8, begin, 8) ||
        !join_read(table + 0x10, &end, 8)) {
        return 0;
    }
    if (!*begin || end < *begin || (size_t)(end - *begin) % 0x20u ||
        (size_t)(end - *begin) / 0x20u > JOIN_KIDS_BUCKETS) {
        return 0;
    }
    return (uint32_t)((size_t)(end - *begin) / 0x20u);
}
/* One bucket's child pointers: 1 with *at and *n (up to JOIN_KIDS_MAX), 0 none or unreadable. */
static int join_kids_at(unsigned char *buckets, uint32_t bucket, unsigned char **at, uint32_t *n) {
    unsigned char *b = NULL, *e = NULL;
    *at = NULL;
    *n = 0;
    if (!join_read(buckets + 0x20u * bucket, &b, 8) || !join_read(buckets + 0x20u * bucket + 8u, &e, 8) ||
        !b || e < b || (size_t)(e - b) % 8u || (size_t)(e - b) / 8u > JOIN_KIDS_MAX) {
        return 0;
    }
    *at = b;
    *n = (uint32_t)((size_t)(e - b) / 8u);
    return 1;
}
static int join_kids_cmp(const void *a, const void *b) {
    const join_kids_rec *x = a, *y = b;
    if (x->parent != y->parent) {
        return x->parent < y->parent ? -1 : 1;
    }
    if (x->bucket != y->bucket) {
        return x->bucket < y->bucket ? -1 : 1;
    }
    return x->index < y->index ? -1 : x->index > y->index;
}
static void join_capture_kids(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, *buckets;
        uint32_t nb = join_kids_buckets(o, &buckets);
        for (uint32_t k = 0; k < nb; k++) {
            unsigned char *at, *kid[JOIN_KIDS_MAX];
            uint64_t key[JOIN_KIDS_MAX];
            uint32_t n;
            int ours = (int)(t->ids[i].portable >> 63), ok = 1;
            if (!join_kids_at(buckets, k, &at, &n) || n < 2u || !join_read(at, kid, 8u * n)) {
                continue;
            }
            for (uint32_t e = 0; e < n && ok; e++) {
                uint64_t rt = 0;
                unsigned klass;
                ok = kid[e] && join_read(kid[e] + 8, &rt, 8) && rt && (key[e] = join_key(rt, &klass)) != 0;
                for (uint32_t d = 0; ok && d < e; d++) {
                    if (key[d] == key[e]) {
                        ok = 0;
                    }
                }
                if (ok) {
                    ours |= (int)(key[e] >> 63);
                }
            }
            if (!ok || !ours) {
                /* a child without a key: no record; a bucket of the save alone: a load gives that order */
                continue;
            }
            for (uint32_t e = 0; e < n; e++) {
                join_kids_rec r;
                memset(&r, 0, sizeof(r));
                r.parent = t->ids[i].portable;
                r.child = key[e];
                r.bucket = k;
#ifdef JW_PLANT_KIDSINDEX
                r.index = e + 1u;
#else
                r.index = e;
#endif
                if (!JOIN_PUSH(t->kids, t->nkids, cap, r)) {
                    return;
                }
            }
        }
    }
    if (t->nkids > 1) {
        qsort(t->kids, t->nkids, sizeof(*t->kids), join_kids_cmp);
    }
    uint32_t n = 0; /* each place once */
    for (uint32_t i = 0; i < t->nkids; i++) {
        if (!n || join_kids_cmp(&t->kids[n - 1], &t->kids[i])) {
            t->kids[n++] = t->kids[i];
        }
    }
    t->nkids = n;
}
/* The session's order to the bucket's children in one of the object's lists of all children. */
static void join_kids_list(unsigned char *vector, unsigned char **have, unsigned char **want, uint32_t m) {
    unsigned char *b = NULL, *e = NULL;
    uint32_t pos[JOIN_KIDS_MAX], k = 0;
    if (!join_read(vector, &b, 8) || !join_read(vector + 8, &e, 8) || !b || e <= b || (size_t)(e - b) % 8u ||
        (size_t)(e - b) / 8u > JOIN_KIDS_LIST_MAX) {
        return;
    }
    uint32_t n = (uint32_t)((size_t)(e - b) / 8u);
    for (uint32_t i = 0; i < n; i++) {
        unsigned char *p = NULL;
        if (!join_read(b + 8u * i, &p, 8)) {
            return;
        }
        for (uint32_t d = 0; d < m; d++) {
            if (p == have[d]) {
                if (k >= m) {
                    return;
                }
                pos[k++] = i;
                break;
            }
        }
    }
    if (k != m) {
        return; /* not this list, or not all of them in it: left */
    }
    for (uint32_t j = 0; j < m; j++) {
        memcpy(b + 8u * pos[j], &want[j], 8);
    }
}
static void join_admit_kids(const join_tables *s, const join_tables *mine) {
    join_kids_written = join_kids_equal = join_kids_apart = join_kids_missing = 0;
    if (!join_kids_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nkids;) {
        const join_kids_rec *g = &s->kids[i];
        uint32_t m = 1, n = 0;
        while (i + m < s->nkids && s->kids[i + m].parent == g->parent && s->kids[i + m].bucket == g->bucket) {
            ++m;
        }
        i += m;
        unsigned char *o = join_object(join_runtime_of(mine, g->parent)), *buckets, *at, *have[JOIN_KIDS_MAX],
                      *want[JOIN_KIDS_MAX];
        if (m > JOIN_KIDS_MAX || g->bucket >= join_kids_buckets(o, &buckets) ||
            !join_kids_at(buckets, g->bucket, &at, &n) || n != m || !join_read(at, have, 8u * n)) {
            ++join_kids_missing;
            continue;
        }
        int ok = 1;
        for (uint32_t e = 0; e < m && ok; e++) {
            int found = 0;
            want[e] = join_object(join_runtime_of(mine, g[e].child));
            for (uint32_t d = 0; want[e] && d < m; d++) {
                if (have[d] == want[e]) {
                    found = 1;
                }
            }
            for (uint32_t d = 0; d < e; d++) {
                if (want[d] == want[e]) {
                    found = 0;
                }
            }
            ok = found;
        }
        if (!ok) {
            ++join_kids_apart;
            continue;
        }
        if (!memcmp(have, want, 8u * m)) {
            ++join_kids_equal;
            continue;
        }
        memcpy(at, want, 8u * m);
        join_kids_list(o + JOIN_KIDS_LIST_A, have, want, m);
#ifdef JW_PLANT_KIDSLIST
        (void)want;
#else
        join_kids_list(o + JOIN_KIDS_LIST_B, have, want, m);
#endif
        ++join_kids_written;
    }
}

/* ---- DOOR: the containers' dock doors ---- */

/* A container sets its dock doors up once, a byte and a map of its doors, and takes them down as its state
 * changes; the doors' opening asks the byte first. The byte is not saved and a load sets every container up,
 * so a ship built during the session had its doors open at a trade on the joiner alone. The map holds an
 * entry per door that is open or closing, mostly empty on the session, while a load's set-up puts entries in.
 * The saver records every container whose byte is 0 or whose map is empty. With native_gate_join_door (a join
 * default) the joiner takes its map down where the session's is empty, and the byte where that is 0, as the
 * engine's inlined code does. Counted in the JOIN status row (door=). */
#define JOIN_DOOR_READY 0x9c9u
#define JOIN_DOOR_MAP 0x9d0u
#define JOIN_DOOR_FREE 0x174f74cu
#define JOIN_DOOR_ENTRY 0x70u
#define JOIN_DOOR_MAX 4096u
/* in Rust: session/join/join_world/state.rs */
static int join_door_on;
static uint64_t join_door_written, join_door_equal, join_door_missing;
static void join_door_free_native(void *p, size_t bytes) {
    ((void (*)(void *, size_t, unsigned))(void *)(X4P(JOIN_DOOR_FREE)))(p, bytes, 0x40u);
}
/* in Rust: session/join/join_world/state.rs */
static void (*join_door_free)(void *, size_t) = join_door_free_native; /* tests replace it */
/* One block's entries: readable and sane? */
static int join_door_block_ok(unsigned char *block, uint64_t *n, unsigned char **next) {
    if (!block || !join_read(block, n, 8) || *n > JOIN_DOOR_MAX || !join_read(block + 8, next, 8)) {
        return 0;
    }
    for (uint64_t i = 0; i < *n; i++) {
        unsigned char *e = block + 0x10u + JOIN_DOOR_ENTRY * i, *data;
        uint64_t used, cap;
        if (!join_read(e, &used, 8) || !join_read(e + 0x28, &data, 8) || !join_read(e + 0x48, &cap, 8) ||
            (used && (cap < 4u || cap > JOIN_DOOR_MAX || (cap != 4u && !data)))) {
            return 0;
        }
    }
    return 1;
}
static void join_door_block_vectors(unsigned char *block, uint64_t n) {
    for (uint64_t i = 0; i < n; i++) {
        unsigned char *e = block + 0x10u + JOIN_DOOR_ENTRY * i, *data;
        uint64_t used, cap;
        memcpy(&used, e, 8);
        memcpy(&data, e + 0x28, 8);
        memcpy(&cap, e + 0x48, 8);
        if (used && cap != 4u) {
            join_door_free(data, (size_t)((cap * 8u + 0x3fu) & ~(uint64_t)0x3fu));
        }
    }
}
/* The doors' map taken down: 1 done (or empty already), 0 it does not read as the map (nothing written). */
static int join_door_clear(unsigned char *m) {
    uint64_t count = 0, n = 0, zero = 0;
    unsigned char *first = NULL, *next = NULL, *null = NULL;
    if (!join_read(m + 8, &count, 8)) {
        return 0;
    }
    if (!count) {
        return 1;
    }
    if (!join_read(m + 0x38, &first, 8) || !join_door_block_ok(first, &n, &next) || !n) {
        return 0;
    }
    {
        unsigned blocks = 0;
        uint64_t k;
        unsigned char *b = next, *after; /* every further block read before anything is written */
        while (b) {
            if (++blocks > 64u || !join_door_block_ok(b, &k, &after)) {
                return 0;
            }
            b = after;
        }
    }
    join_door_block_vectors(first, n);
    for (uint64_t i = 0; i < n; i++) {
        unsigned char *e = first + 0x10u + JOIN_DOOR_ENTRY * i,
                      *link = i + 1u < n ? e + JOIN_DOOR_ENTRY : NULL;
        memcpy(e, &zero, 8);
        memcpy(e + 8, &zero, 8);
        memcpy(e + 0x10, &link, 8);
    }
    memcpy(first + 8, &null, 8);
    while (next) {
        uint64_t k;
        unsigned char *after;
        memcpy(&k, next, 8);
        memcpy(&after, next + 8, 8);
        join_door_block_vectors(next, k);
        join_door_free(next, (size_t)((k * JOIN_DOOR_ENTRY + 0x4fu) & ~(uint64_t)0x3fu));
        next = after;
    }
    {
        unsigned char *head = first + 0x10u;
        memcpy(m + 8, &zero, 8);
#ifdef JW_PLANT_DOORSPACE
        n = 0;
#endif
        memcpy(m + 0x30, &n, 8);
        memcpy(m + 0x10, &head, 8);
        memcpy(m + 0x20, &m, 8);
        memcpy(m + 0x28, &zero, 8);
    }
    return 1;
}
static int join_door_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_door_rec *)a)->portable, y = ((const join_door_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_door(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, ready = 1;
        uint32_t kind;
        uint64_t used = 1;
        join_door_rec r;
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_DOOR_READY, &ready, 1) ||
            !join_read(o + JOIN_DOOR_MAP + 8u, &used, 8)) {
            continue;
        }
        r.portable = t->ids[i].portable;
#ifdef JW_PLANT_DOORFLAGS
        r.flags = ready ? 0u : 1u;
#else
        r.flags = (ready ? 0u : 1u) | (used ? 0u : 2u);
#endif
        if (!r.flags) {
            continue;
        }
        if (!JOIN_PUSH(t->door, t->ndoor, cap, r)) {
            return;
        }
    }
    if (t->ndoor > 1) {
        qsort(t->door, t->ndoor, sizeof(*t->door), join_door_cmp);
    }
    uint32_t n = 0; /* each container once */
    for (uint32_t i = 0; i < t->ndoor; i++) {
        if (!n || t->door[n - 1].portable != t->door[i].portable) {
            t->door[n++] = t->door[i];
        }
    }
    t->ndoor = n;
}
static void join_admit_door(const join_tables *s, const join_tables *mine) {
    join_door_written = join_door_equal = join_door_missing = 0;
    if (!join_door_on) {
        return;
    }
    for (uint32_t i = 0; i < s->ndoor; i++) {
        unsigned char *o = join_object(join_runtime_of(mine, s->door[i].portable)), ready = 0, zero = 0;
        uint32_t kind;
        uint64_t used = 0;
        int down = (int)(s->door[i].flags & 1u),
            empty = (int)(s->door[i].flags & 3u) != 0; /* doors that are down have no map either */
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_DOOR_READY, &ready, 1) ||
            !join_read(o + JOIN_DOOR_MAP + 8u, &used, 8)) {
            ++join_door_missing;
            continue;
        }
        if (!(down && ready) && !(empty && used)) {
            ++join_door_equal;
            continue;
        }
        if (!join_door_clear(o + JOIN_DOOR_MAP)) {
            ++join_door_missing;
            continue;
        }
        if (down && ready) {
            memcpy(o + JOIN_DOOR_READY, &zero, 1);
        }
        ++join_door_written;
    }
}
#endif
