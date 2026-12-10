/* Join part: the saver's AI, MD, identity and gone-row capture. Included by session/join/join.h only. */

/* ---- The capture site that refused ---- */

#ifndef X4MP_RUST_JOIN /* the part's C; Rust: src/native/rust/engine (join_capture_sref: both builds) */
/* The capture site that refused, numbered in source order, for the failure detail. Every site leaves the raw
 * fields of its record in join_fault. */
static unsigned join_cap_site;
#define JOIN_CAP_FAIL(k)     \
    do {                     \
        join_cap_site = (k); \
        return 0;            \
    } while (0)

/* ---- AI contexts, timed wakes, wake vectors, MD heap (main thread at T, MoveWorker joined) ---- */

/* Every context on the global list; one that is no live AIScriptContext refuses (the list holds nothing
 * else). */
static int join_capture_ctx(const join_engine *e, join_tables *t) {
    uintptr_t *list = NULL;
    uint32_t n = 0, cap = 0;
    if (!join_ctx_list(e, &list, &n)) {
        JOIN_CAP_FAIL(1);
    }
    for (uint32_t i = 0; i < n; i++) {
        join_ctx_rec k;
        unsigned flags;
        if (!join_ctx_key(e, list[i], &k, &flags)) {
            join_note_ctx("ctx", i, list[i]);
            free(list);
            JOIN_CAP_FAIL(2);
        }
        if (!JOIN_PUSH(t->ctx, t->nctx, cap, k)) {
            join_note("ctx#%u,check=memory", i);
            free(list);
            JOIN_CAP_FAIL(3);
        }
    }
    free(list);
    qsort(t->ctx, t->nctx, sizeof(*t->ctx), join_ctx_cmp);
    uint32_t ambiguous = 0;
    for (uint32_t i = 1; i < t->nctx; i++) {
        if (!join_ctx_cmp(&t->ctx[i - 1], &t->ctx[i])) {
            ++ambiguous;
        }
    }
    t->gate.ctx_count = t->nctx;
    t->gate.ambiguous = ambiguous;
    return 1;
}
/* In-order successor in the intrusive tree (AIDirector::Move's walk); header when none. */
static uintptr_t join_tree_next(uintptr_t node, uintptr_t header) {
    uintptr_t right = 0, p = 0, cur = node;
    if (!join_read((void *)(node + 0x10), &right, 8)) {
        join_note("check=tree_right,node=%llx", JOIN_P(node));
        JOIN_CAP_FAIL(4);
    }
    if (right) {
        for (uintptr_t left;;) {
            if (!join_read((void *)(right + 8), &left, 8)) {
                join_note("check=tree_left,node=%llx,at=%llx", JOIN_P(node), JOIN_P(right));
                JOIN_CAP_FAIL(5);
            }
            if (!left) {
                return right;
            }
            right = left;
        }
    }
    for (unsigned guard = 0; guard < 128; guard++) {
        uintptr_t left = 0;
        if (!join_read((void *)cur, &p, 8) || !p) {
            join_note("check=tree_parent,node=%llx,at=%llx,parent=%llx", JOIN_P(node), JOIN_P(cur),
                      JOIN_P(p));
            JOIN_CAP_FAIL(6);
        }
        if (p == header) {
            return header;
        }
        if (!join_read((void *)(p + 8), &left, 8)) {
            join_note("check=tree_up,node=%llx,parent=%llx", JOIN_P(node), JOIN_P(p));
            JOIN_CAP_FAIL(7);
        }
        if (left == cur) {
            return p;
        }
        cur = p;
    }
    join_note("check=tree_depth,node=%llx", JOIN_P(node));
    JOIN_CAP_FAIL(8);
}
static int join_capture_wake(const join_engine *e, join_tables *t) {
    uintptr_t header = (uintptr_t)(e->director + JOIN_DIR_TREE), node = 0;
    uint64_t size = 0;
    uint32_t cap = 0;
    if (!join_read((void *)(header + JOIN_TREE_FIRST), &node, 8) ||
        !join_read((void *)(header + JOIN_TREE_SIZE), &size, 8) || size > JOIN_MAX_RECORDS) {
        join_note("check=tree_header,header=%llx,first=%llx,size=%llu", JOIN_P(header), JOIN_P(node),
                  (unsigned long long)size);
        JOIN_CAP_FAIL(9);
    }
    uint64_t seen = 0;
    while (node && node != header) {
        uint64_t key = 0;
        uintptr_t ctx = 0;
        join_ctx_rec k;
        unsigned flags = 0;
        join_wake_rec w;
        memset(&w, 0, sizeof(w));
        if (++seen > size || !join_read((void *)(node + JOIN_NODE_KEY), &key, 8) ||
            !join_read((void *)(node + JOIN_NODE_CTX), &ctx, 8)) {
            join_note("wake#%u,check=node,node=%llx,size=%llu", t->nwake, JOIN_P(node),
                      (unsigned long long)size);
            JOIN_CAP_FAIL(10);
        }
        if (!ctx || !join_ctx_key(e, ctx, &k, &flags)) {
            join_note_ctx("wake", t->nwake, ctx);
            join_note_more(",node=%llx", JOIN_P(node));
            JOIN_CAP_FAIL(11);
        }
        uint64_t due = 0;
        uintptr_t back = 0;
        if (!join_read((void *)(ctx + JOIN_CTX_REASON), &w.reason, 4) ||
            !join_read((void *)(ctx + JOIN_CTX_DUE), &due, 8) ||
            !join_read((void *)(ctx + JOIN_CTX_NODE), &back, 8)) {
            join_note("wake#%u,check=ctx_fields,ctx=%llx", t->nwake, JOIN_P(ctx));
            JOIN_CAP_FAIL(12);
        }
        w.owner = k.owner;
        w.script = k.script;
        w.klass = k.klass;
        w.version = k.version;
        w.due = key;
        w.flags = flags | (due != key ? 2u : 0u) | (back != node ? 4u : 0u);
        if (!JOIN_PUSH(t->wake, t->nwake, cap, w)) {
            join_note("wake#%u,check=memory", t->nwake);
            JOIN_CAP_FAIL(13);
        }
        node = join_tree_next(node, header);
    }
    if (!node) {
        return 0; /* join_tree_next refused: its site and note stand */
    }
    if (seen != size) {
        join_note("check=tree_count,seen=%llu,size=%llu", (unsigned long long)seen, (unsigned long long)size);
        JOIN_CAP_FAIL(14);
    }
    t->gate.wake_count = t->nwake;
    return 1;
}
static int join_capture_vec(const join_engine *e, join_tables *t) {
    uint32_t cap = 0;
    if (!join_read(e->director + JOIN_DIR_VEC_INDEX, &t->gate.vec_index, 4)) {
        join_note("check=vec_index,director=%llx", JOIN_P(e->director));
        JOIN_CAP_FAIL(15);
    }
    for (uint32_t v = 0; v < 2; v++) {
        uintptr_t begin = 0, end = 0;
        uint32_t position = 0;
        unsigned char *vec = e->director + JOIN_DIR_VEC + v * 0x18u;
        if (!join_read(vec, &begin, 8) || !join_read(vec + 8, &end, 8) || end < begin || (end - begin) % 8) {
            join_note("vec%u,check=vector,begin=%llx,end=%llx", v, JOIN_P(begin), JOIN_P(end));
            JOIN_CAP_FAIL(16);
        }
        for (uintptr_t p = begin; p < end; p += 8) {
            uintptr_t ctx = 0;
            join_ctx_rec k;
            unsigned flags;
            join_vec_rec r;
            memset(&r, 0, sizeof(r));
            unsigned at = (unsigned)((p - begin) / 8);
            if (!join_read((void *)p, &ctx, 8)) {
                join_note("vec%u#%u,check=entry,at=%llx", v, at, JOIN_P(p));
                JOIN_CAP_FAIL(17);
            }
            if (!ctx) {
                continue; /* a hole left by ClearWake */
            }
            if (!join_ctx_key(e, ctx, &k, &flags)) {
                join_note_ctx("vec", at, ctx);
                join_note_more(",vector=%u", v);
                JOIN_CAP_FAIL(18);
            }
            if (!join_read((void *)(ctx + JOIN_CTX_MASK), &r.mask, 4)) {
                join_note("vec%u#%u,check=mask,ctx=%llx", v, at, JOIN_P(ctx));
                JOIN_CAP_FAIL(18);
            }
            r.owner = k.owner;
            r.script = k.script;
            r.klass = k.klass;
            r.version = k.version;
            r.vector = v;
            r.position = position++;
            if (!JOIN_PUSH(t->vec, t->nvec, cap, r)) {
                join_note("vec%u#%u,check=memory", v, at);
                JOIN_CAP_FAIL(19);
            }
        }
        if (v) {
            t->gate.vec1 = position;
        } else {
            t->gate.vec0 = position;
        }
    }
    return 1;
}
static uint32_t join_vector_count(unsigned char *at) {
    uintptr_t begin = 0, end = 0;
    if (!join_read(at, &begin, 8) || !join_read(at + 8, &end, 8) || end < begin) {
        return UINT32_MAX;
    }
    return (uint32_t)((end - begin) / 8);
}
static int join_capture_md(const join_engine *e, join_tables *t) {
    uintptr_t begin = 0, end = 0;
    uint32_t cap = 0;
    if (!join_read(e->scheduler + JOIN_MD_HEAP, &begin, 8) ||
        !join_read(e->scheduler + JOIN_MD_HEAP + 8, &end, 8) || end < begin || (end - begin) % 24 ||
        !join_read(e->md_seq, &t->gate.md_seq, 4)) {
        join_note("check=md_heap,begin=%llx,end=%llx", JOIN_P(begin), JOIN_P(end));
        JOIN_CAP_FAIL(20);
    }
    for (uintptr_t p = begin; p < end; p += 24) {
        unsigned char entry[24];
        uintptr_t cue;
        join_md_rec r;
        memset(&r, 0, sizeof(r));
        unsigned at = (unsigned)((p - begin) / 24);
        if (!join_read((void *)p, entry, 24)) {
            join_note("md#%u,check=entry,at=%llx", at, JOIN_P(p));
            JOIN_CAP_FAIL(21);
        }
        memcpy(&r.time, entry, 8);
        memcpy(&r.seq, entry + 8, 4);
        memcpy(&r.kind, entry + 12, 4);
        memcpy(&cue, entry + 16, 8);
        if (!cue) {
            ++t->gate.md_void;
            continue;
        }
        if (!join_cue_key(e, cue, &r)) {
            join_note_record("md#%u,kind=%u,seq=%u,time=%.17g,cue=%llx", at, r.kind, r.seq,
                             join_double(r.time), JOIN_P(cue));
            JOIN_CAP_FAIL(22);
        }
        if (!JOIN_PUSH(t->md, t->nmd, cap, r)) {
            join_note("md#%u,check=memory", at);
            JOIN_CAP_FAIL(23);
        }
    }
    t->gate.md_count = t->nmd;
    t->gate.md_release = join_vector_count(e->scheduler + JOIN_MD_RELEASE);
    t->gate.md_queued = join_vector_count(e->scheduler + JOIN_MD_QUEUED);
    return 1;
}

/* ---- Identities ---- */

static int join_id_cmp(const void *a, const void *b) {
    const join_id_rec *x = a, *y = b;
    return x->runtime < y->runtime ? -1 : x->runtime > y->runtime;
}
static int join_capture_ids(join_tables *t) {
    uint32_t cap = 0;
    if (world_identities) {
        for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY; i++) {
            const world_identity_entry *e = &world_identities[i];
            if (!e->runtime) {
                continue;
            }
            join_id_rec r = {e->runtime, e->saved, WORLD_KEY_SAVED, 0};
            if (!JOIN_PUSH(t->ids, t->nids, cap, r)) {
                return 0;
            }
        }
    }
    if (created_enabled() && created_live) {
        AcquireSRWLockShared(&created_lock);
        int ok = 1;
        for (unsigned i = 0; i < created_live_count && ok; i++) {
            /* pad 1: this session's census holds the object's row, so a joiner takes the row at its first
             * capture even when the object is gone by then. */
            join_id_rec r = {created_live[i].runtime, created_live[i].created, WORLD_KEY_CREATED,
                             created_live[i].captured ? 1u : 0u};
            ok = JOIN_PUSH(t->ids, t->nids, cap, r);
        }
        t->gate.created_live = created_live_count;
        ReleaseSRWLockShared(&created_lock);
        if (!ok) {
            return 0;
        }
    }
    qsort(t->ids, t->nids, sizeof(*t->ids), join_id_cmp);
    for (uint32_t i = 1; i < t->nids; i++) {
        if (t->ids[i].runtime == t->ids[i - 1].runtime) {
            return 0;
        }
    }
    t->gate.identities = t->nids;
    t->gate.created_generation = (uint64_t)InterlockedCompareExchange64(&world_created_generation, 0, 0);
    return 1;
}

/* ---- Gone rows ---- */

/* GONE: the census rows of this session whose object is gone at T. The census keeps a row for every snapshot
 * object and every created object a capture saw, alive or not; a joiner's rows come from the save, which
 * holds the living. */
static int join_gone_cmp(const void *a, const void *b) {
    const uint64_t x = ((const join_gone_rec *)a)->portable, y = ((const join_gone_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
/* Every saved row at T, whether its object is gone or not, and every created row whose object is gone. A
 * joiner adds an absent row for each it lacks and keeps its own. Saved rows of objects still in the map
 * travel too: the save can leave such an object out. A living created object's row travels in IDS instead
 * (pad 1, join_row_keys). */
static int join_capture_gone(join_tables *t, world_hash_find_fn find, void *map) {
    if (!world_hash_items || !map) {
        return 1; /* no census on this session: nothing to carry */
    }
    uint32_t cap = 0;
    for (unsigned i = 0; i < world_hash_count + world_hash_created_count; i++) {
        const world_hash_item *item = world_hash_item_at(i);
        if ((item->saved >> 63) && item->runtime && find(map, item->runtime, 4)) {
            continue;
        }
        const join_gone_rec r = {item->saved};
        if (!JOIN_PUSH(t->gone, t->ngone, cap, r)) {
            return 0;
        }
    }
    if (t->ngone) {
        qsort(t->gone, t->ngone, sizeof(*t->gone), join_gone_cmp);
    }
    for (uint32_t i = 0; i < t->ngone; i++) {
        if (!t->gone[i].portable || (i && t->gone[i - 1].portable == t->gone[i].portable)) {
            return 0;
        }
    }
    return 1;
}
/* session/world_hash.h's first capture on a joiner: the created objects whose census row the session held at
 * T (IDS pad 1), their portable keys; 0 none. */
static uint32_t join_row_keys(const uint64_t **keys) {
    static uint64_t *rows;
    static uint32_t nrows;
    static const join_id_rec *from;
    static uint32_t from_n;
    if (!join_rx.loaded || join_rx.t.version < 13 || !join_rx.t.ids) {
        return 0;
    }
    if (from != join_rx.t.ids || from_n != join_rx.t.nids) { /* built once per package */
        free(rows);
        rows = NULL;
        nrows = 0;
        from = join_rx.t.ids;
        from_n = join_rx.t.nids;
        uint32_t n = 0;
        for (uint32_t i = 0; i < join_rx.t.nids; i++) {
            n += join_rx.t.ids[i].klass == WORLD_KEY_CREATED && join_rx.t.ids[i].pad == 1u;
        }
        rows = n ? malloc(n * sizeof(*rows)) : NULL;
        if (rows) {
            for (uint32_t i = 0; i < join_rx.t.nids; i++) {
                if (join_rx.t.ids[i].klass == WORLD_KEY_CREATED && join_rx.t.ids[i].pad == 1u) {
                    rows[nrows++] = join_rx.t.ids[i].portable;
                }
            }
        }
    }
    *keys = rows;
    return nrows;
}
/* session/world_hash.h's first capture on a joiner: the session's rows of gone objects, sorted (0 none). */
static uint32_t join_gone_keys(const uint64_t **keys) {
    if (!join_rx.loaded || join_rx.t.version < 13 || !join_rx.t.ngone) {
        return 0;
    }
    *keys = &join_rx.t.gone[0].portable;
    return join_rx.t.ngone;
}
static int join_fixture_any(const join_gate_rec *g) {
    for (unsigned i = 0; i < 12; i++) {
        if (g->fixture[i]) {
            return 1;
        }
    }
    return 0;
}
#endif /* X4MP_RUST_JOIN */
static void join_capture_sref(join_tables *t); /* session/join/join_sref.h: the capture calls it */
