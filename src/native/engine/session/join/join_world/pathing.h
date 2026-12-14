/* Join world part: the PATH and REGION savers (version 4) and the FLIGHT capture's scratch. Included by
 * session/join/join_world.h only. */

/* ---- The PATH saver ---- */

#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/path_capture.rs */
/* The nodes of a ring list from its sentinel, every link checked both ways, and their count. 0 with
 * join_fault. */
static int join_path_ring(uintptr_t sentinel, uint64_t count, uintptr_t **out, const char *what) {
    uintptr_t *nodes = NULL, prev = sentinel, node = 0, back = 0;
    *out = NULL;
    if (!sentinel || count > JOIN_PATH_LIST_MAX) {
        return join_note("path,check=%s,sentinel=%llx,count=%llu", what, JOIN_P(sentinel),
                         (unsigned long long)count);
    }
    if (count && !(nodes = malloc((size_t)count * sizeof(*nodes)))) {
        return join_note("memory");
    }
    if (!join_read((void *)(sentinel + 8), &node, 8)) {
        free(nodes);
        return join_note("path,check=%s_head", what);
    }
    for (uint64_t i = 0; i < count; i++) {
        uintptr_t next = 0;
        if (!node || node == sentinel || !join_read((void *)node, &back, 8) || back != prev ||
            !join_read((void *)(node + 8), &next, 8)) {
            free(nodes);
            return join_note("path,check=%s_link,index=%llu,node=%llx", what, (unsigned long long)i,
                             JOIN_P(node));
        }
        nodes[i] = node;
        prev = node;
        node = next;
    }
    if (node != sentinel || !join_read((void *)sentinel, &back, 8) || back != prev) {
        free(nodes);
        return join_note("path,check=%s_close,count=%llu,end=%llx", what, (unsigned long long)count,
                         JOIN_P(node));
    }
    *out = nodes;
    return 1;
}
/* A list node's Agent's owner by its portable ID (0: none). */
static uint64_t join_path_owner(uintptr_t node) {
    uintptr_t agent = 0, owner = 0;
    uint64_t runtime = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (!join_read((void *)(node + 0x10), &agent, 8) || !agent ||
        !join_read((void *)(agent + PATH_DET_AGENT_OWNER), &owner, 8) || !owner ||
        !join_read((void *)(owner + 8), &runtime, 8) || !runtime) {
        return 0;
    }
    uint64_t key = join_key(runtime, &klass);
    return klass == WORLD_KEY_NONE ? 0 : key;
}
static unsigned char *join_path_manager(void) {
    unsigned char *m = NULL;
    return join_read(X4P(JOIN_PATH_MANAGER), &m, 8) ? m : NULL;
}
/* A batch vector's bounds: 0 unless a whole number of batches within the bound. */
static int join_path_vector(const unsigned char *manager, unsigned v, uintptr_t *begin, uint32_t *count) {
    uintptr_t bounds[2] = {0, 0};
    if (!join_read(manager + JOIN_PATH_VECTORS + 0x18u * v, bounds, 16) || bounds[1] < bounds[0] ||
        (bounds[1] - bounds[0]) % JOIN_PATH_BATCH ||
        (bounds[1] - bounds[0]) / JOIN_PATH_BATCH > JOIN_PATH_BATCHES_MAX) {
        return 0;
    }
    *begin = bounds[0];
    *count = (uint32_t)((bounds[1] - bounds[0]) / JOIN_PATH_BATCH);
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
typedef struct {
    unsigned char flag;
    uint64_t count;
    uintptr_t sentinel, cursor;
} join_path_batch;
/* Kept C (the admission's; the Rust saver reads a batch itself): join_path_batch is not in rust.h's view. */
static int join_path_batch_read(uintptr_t at, join_path_batch *b) {
    return join_read((void *)at, &b->flag, 1) && join_read((void *)(at + 8), &b->count, 8) &&
           join_read((void *)(at + 0x10), &b->sentinel, 8) && join_read((void *)(at + 0x18), &b->cursor, 8);
}
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/path_capture.rs */
/* The saver: PATH. 0 with join_fault. */
static int join_capture_path(join_tables *t) {
    unsigned char *manager = join_path_manager();
    uint32_t cap = 0, nb[2];
    uintptr_t begin[2];
    uint64_t next[2];
    if (!manager) {
        return join_note("path,check=manager");
    }
    if (!join_read(manager + JOIN_PATH_NEXT, next, 16)) {
        return join_note("path,check=next");
    }
    for (unsigned v = 0; v < 2; v++) {
        if (!join_path_vector(manager, v, &begin[v], &nb[v]) || (nb[v] ? next[v] >= nb[v] : next[v] != 0)) {
            return join_note("path,check=vector,vector=%u,next=%llu", v, (unsigned long long)next[v]);
        }
        join_path_rec r = {0, JOIN_PATH_KIND_MANAGER, v, nb[v], 0, (uint32_t)next[v], 0};
        if (!JOIN_PUSH(t->path, t->npath, cap, r)) {
            return join_note("memory");
        }
    }
    for (int members = 0; members < 2; members++) {
        for (unsigned v = 0; v < 2; v++) {
            for (uint32_t b = 0; b < nb[v]; b++) {
                join_path_batch batch;
                uintptr_t *nodes = NULL;
                uint32_t cursor = 0;
                if (!join_path_batch_read(begin[v] + (uintptr_t)b * JOIN_PATH_BATCH, &batch)) {
                    return join_note("path,check=batch,vector=%u,batch=%u", v, b);
                }
                if (!join_path_ring(batch.sentinel, batch.count, &nodes, "batch")) {
                    join_note_more(",vector=%u,batch=%u", v, b);
                    return 0;
                }
                while (cursor < batch.count && nodes[cursor] != batch.cursor) {
                    ++cursor;
                }
                if (batch.count ? cursor == batch.count : batch.cursor != batch.sentinel) {
                    free(nodes);
                    return join_note("path,check=cursor,vector=%u,batch=%u,cursor=%llx", v, b,
                                     JOIN_P(batch.cursor));
                }
                int ok = 1;
                if (!members) {
                    join_path_rec r = {0,      JOIN_PATH_KIND_BATCH,  v,         b,
                                       cursor, (uint32_t)batch.count, batch.flag};
                    ok = JOIN_PUSH(t->path, t->npath, cap, r);
                } else {
                    for (uint32_t i = 0; i < batch.count && ok; i++) {
                        uint64_t key = join_path_owner(nodes[i]);
                        join_path_rec r = {key, JOIN_PATH_KIND_MEMBER,     v, b, i,
                                           0,   key ? 0u : JOIN_PATH_LOCAL};
                        ok = JOIN_PUSH(t->path, t->npath, cap, r);
                    }
                }
                free(nodes);
                if (!ok) {
                    return join_note("memory");
                }
            }
        }
    }
    uint64_t count = 0;
    uintptr_t sentinel = 0, *nodes = NULL;
    if (!join_read(manager + JOIN_PATH_PENDING, &count, 8) ||
        !join_read(manager + JOIN_PATH_PENDING + 8, &sentinel, 8)) {
        return join_note("path,check=pending");
    }
    if (!join_path_ring(sentinel, count, &nodes, "pending")) {
        return 0;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint64_t key = join_path_owner(nodes[i]);
        join_path_rec r = {key, JOIN_PATH_KIND_PENDING, 0, 0, i, 0, key ? 0u : JOIN_PATH_LOCAL};
        if (!JOIN_PUSH(t->path, t->npath, cap, r)) {
            free(nodes);
            return join_note("memory");
        }
    }
    free(nodes);
    if (!join_path_shape(t->path, t->npath)) {
        return join_note("path,check=shape");
    }
    return 1;
}

/* ---- The REGION saver ---- */

static int join_region_cmp(const void *a, const void *b) {
    const join_region_rec *x = a, *y = b;
    if (x->region != y->region) {
        return x->region < y->region ? -1 : 1;
    }
    return x->field < y->field ? -1 : x->field > y->field;
}
/* A region's field vector (+0x288); 0 unless readable and bounded. */
static int join_region_fields(const unsigned char *region, uintptr_t *begin, uint32_t *count) {
    uintptr_t bounds[2] = {0, 0};
    if (!join_read(region + REGION_RNG_FIELDS, bounds, 16) || bounds[1] < bounds[0] ||
        (bounds[1] - bounds[0]) % 8 || (bounds[1] - bounds[0]) / 8 > REGION_RNG_FIELD_MAX ||
        (bounds[1] > bounds[0] && !bounds[0])) {
        return 0;
    }
    *begin = bounds[0];
    *count = (uint32_t)((bounds[1] - bounds[0]) / 8);
    return 1;
}
/* The field at index i when it is a DamageField; NULL otherwise. */
static unsigned char *join_region_damage(uintptr_t begin, uint32_t i) {
    unsigned char *field = NULL;
    uintptr_t vtable = 0;
    return join_read((void *)(begin + 8u * (uintptr_t)i), &field, 8) && field &&
                           join_read(field, &vtable, 8) && vtable == (uintptr_t)(X4P(REGION_RNG_FIELD_VTABLE))
                   ? field
                   : NULL;
}
/* The saver: a region's damage fields into REGION. 0 with join_fault. */
static int join_capture_region(join_tables *t, const unsigned char *region, uint64_t portable,
                               uint32_t *cap) {
    uintptr_t begin = 0;
    uint32_t n = 0;
    if (!join_region_fields(region, &begin, &n)) {
        return join_note("region,id=%llx,check=fields", (unsigned long long)portable);
    }
    for (uint32_t i = 0; i < n; i++) {
        unsigned char *field = join_region_damage(begin, i);
        join_region_rec g = {portable, 0, 0, i, 0};
        if (!field) {
            continue;
        }
        if (!join_read(field + REGION_RNG_LAST, &g.last, 8) ||
            !join_read(field + REGION_RNG_DUE, &g.due, 8)) {
            return join_note("region,id=%llx,field=%u,check=times", (unsigned long long)portable, i);
        }
        if (!JOIN_PUSH(t->region, t->nregion, *cap, g)) {
            return join_note("memory");
        }
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- The FLIGHT capture's scratch ---- */

/* The object walk (join_capture_objects, in the second half) runs after the tables and identities: HEALTH,
 * POSE, SHIELD, NAV and ATTN of every present object, REGION of every hazard region, then KEYS and PATH. */
/* join_capture_flight's buffers: a navigation Agent's flight model goes into FLIGHT, a linear model's spline
 * into SPLINE. A model the record cannot hold whole is flagged (JOIN_FLIGHT_OTHER, _UNCARRIED, _WORD), never
 * refused; a layout that is not the pinned one is refused (0 with join_fault). */
static unsigned char join_flight_segments[JOIN_FLIGHT_SEGMENTS * JOIN_FLIGHT_SEGMENT];
static unsigned char join_flight_pairs[JOIN_FLIGHT_PAIRS * 8u];
