/* Join world part: REGION and PATH on the joiner. Included by session/join/join_world.h only. */

/* ---- REGION ---- */

#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/created_paths.rs */
/* REGION into the joiner: each region field's last and due times as the session's. */
static int join_admit_region(const join_tables *s, const join_tables *mine) {
    unsigned rows = 0;
    for (uint32_t i = 0; i < s->nregion; i++) {
        const join_region_rec *g = &s->region[i];
        uint64_t runtime = join_runtime_of(mine, g->region);
        unsigned char *object = join_object(runtime), *field = NULL;
        uintptr_t vtable = 0, begin = 0;
        uint32_t n = 0;
        if (!object) {
            ++join_rx.region_missing;
            join_world_row(&rows, "region side=session id=%016llx field=%u why=missing runtime=%llx",
                           (unsigned long long)g->region, g->field, (unsigned long long)runtime);
            continue;
        }
        if (!join_read(object, &vtable, 8) || vtable != (uintptr_t)(X4P(JOIN_REGION_VTABLE)) ||
            !join_region_fields(object, &begin, &n) || g->field >= n ||
            !(field = join_region_damage(begin, g->field))) {
            ++join_rx.region_shape;
            join_world_row(&rows, "region side=joiner id=%016llx field=%u why=shape vtable=%llx fields=%u",
                           (unsigned long long)g->region, g->field,
                           (unsigned long long)(vtable >= (uintptr_t)image ? X4R(vtable) : vtable), n);
            continue;
        }
        if (join_poke((uintptr_t)field + REGION_RNG_LAST, &g->last, 8) |
            join_poke((uintptr_t)field + REGION_RNG_DUE, &g->due, 8)) {
            ++join_rx.region_fixed;
#ifdef JW_PLANT_CPREGION
            ++join_rx.region_fixed;
#endif
        }
        ++join_rx.region_applied;
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- PATH ---- */

/* One wake of the idle pathing thread with the skip flag set: it takes the game time of T into its clock,
 * runs no pass and clears the flag. 0 with why. Tests replace it. */
static int join_path_prime_native(unsigned char *manager, char *why, size_t cap) {
    int32_t state = 0;
    unsigned char waited = 0, skip = 1;
    HANDLE wake = NULL, done = NULL;
    double time = 0, game = *(double *)(X4P(GAME_RVA));
    if (!join_read(manager + JOIN_PATH_STATE, &state, 4) ||
        !join_read(manager + JOIN_PATH_WAITED, &waited, 1) ||
        !join_read(manager + JOIN_PATH_WAKE, &wake, 8) || !join_read(manager + JOIN_PATH_DONE, &done, 8) ||
        state != 2 || waited != 1 || !wake || !done) {
        snprintf(why, cap, "state=%d,waited=%u", state, waited);
        return 0;
    }
    *(volatile unsigned char *)(manager + JOIN_PATH_SKIP) = 1;
    LONG prior = -1;
    if (!ReleaseSemaphore(wake, 1, &prior)) {
        snprintf(why, cap, "wake");
        return 0;
    }
    if (prior != 0) {
        snprintf(why, cap, "wake_prior=%ld", (long)prior);
        return 0;
    }
    if (WaitForSingleObject(done, 5000) != WAIT_OBJECT_0) {
        snprintf(why, cap, "done");
        return 0;
    }
    skip = *(volatile unsigned char *)(manager + JOIN_PATH_SKIP);
    memcpy(&time, manager + JOIN_PATH_TIME, 8);
    if (skip || time != game) {
        snprintf(why, cap, "skip=%u,time=%.17g/%.17g", skip, time, game);
        return 0;
    }
    return 1;
}
static int (*join_path_prime)(unsigned char *, char *, size_t) = join_path_prime_native;
typedef struct {
    uint64_t key;
    uintptr_t node;
    uint32_t order;
    uint8_t used;
} join_path_node;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/created_paths.rs */
static int join_path_node_cmp(const void *a, const void *b) {
    const join_path_node *x = a, *y = b;
    if (x->key != y->key) {
        return x->key < y->key ? -1 : 1;
    }
    return x->order < y->order ? -1 : x->order > y->order;
}
static join_path_node *join_path_find(join_path_node *nodes, uint32_t n, uint64_t key) {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (nodes[mid].key == key) {
            return &nodes[mid];
        }
        if (nodes[mid].key < key) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}
/* Ring surgery on lists the joiner's pathing thread does not touch now (it waits for its wake). */
static void join_path_unlink(uintptr_t node) {
    uintptr_t prev = *(uintptr_t *)node, next = *(uintptr_t *)(node + 8);
    *(uintptr_t *)(prev + 8) = next;
    *(uintptr_t *)next = prev;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* The joiner's extra Agents' nodes (report mode) go to a ring of the gate's own: no pass assigns or updates
 * them, and RemoveAgent finds them on neither list and frees the Agent without its node. */
static uintptr_t join_path_parked[3];
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/created_paths.rs */
static void join_path_append(uintptr_t sentinel, uintptr_t node);
static void join_path_park(uintptr_t node) {
    if (!join_path_parked[0]) {
        join_path_parked[0] = join_path_parked[1] = (uintptr_t)join_path_parked;
    }
    join_path_append((uintptr_t)join_path_parked, node);
}
static void join_path_append(uintptr_t sentinel, uintptr_t node) {
    uintptr_t last = *(uintptr_t *)sentinel;
    *(uintptr_t *)node = last;
    *(uintptr_t *)(node + 8) = sentinel;
    *(uintptr_t *)(last + 8) = node;
    *(uintptr_t *)sentinel = node;
}
static void join_path_shape_row(unsigned *rows, const char *format, ...) {
    char check[160];
    va_list list;
    va_start(list, format);
    vsnprintf(check, sizeof(check), format, list);
    va_end(list);
    ++join_rx.path_shape;
#ifdef JW_PLANT_R4SHAPE
    ++join_rx.path_shape;
#endif
    join_world_row(rows, "path side=joiner why=shape check=%s", check);
}
/* A nonempty or unreadable ring blocks admission before any pending node is touched. */
#define JOIN_PATH_EMPTY_RING(head, links)                                                              \
    ((head) && join_read((const uintptr_t *)(head), (links), sizeof(links)) && (links)[0] == (head) && \
     (links)[1] == (head))
/* The joiner: PATH, then the pathing thread's wake. A strict joiner that would refuse writes nothing. */
static int join_admit_path(const join_tables *s, int strict) {
    unsigned rows = 0, missing_rows = 0, extra_rows = 0;
    unsigned char *manager = join_path_manager();
    if (!s->npath) {
        join_path_shape_row(&rows, "records");
        return 1;
    }
    if (!manager) {
        join_path_shape_row(&rows, "manager");
        return 1;
    }
    const join_path_rec *r = s->path;
    uintptr_t begin[2];
    uint32_t nb[2];
    for (unsigned v = 0; v < 2; v++) {
        if (!join_path_vector(manager, v, &begin[v], &nb[v]) || nb[v] != r[v].batch) {
            join_path_shape_row(&rows, "batches,vector=%u,joiner=%u,session=%u", v, nb[v], r[v].batch);
            return 1;
        }
    }
    for (unsigned v = 0, at = 2; v < 2; v++) {
        for (uint32_t b = 0; b < nb[v]; b++, at++) {
            join_path_batch batch;
            uintptr_t links[2] = {0, 0};
            if (!join_path_batch_read(begin[v] + (uintptr_t)b * JOIN_PATH_BATCH, &batch) ||
                batch.flag != r[at].flags || batch.count || batch.cursor != batch.sentinel ||
                !JOIN_PATH_EMPTY_RING(batch.sentinel, links)) {
#ifdef JW_PLANT_R4BATCH
                return 1;
#endif
                join_path_shape_row(&rows, "batch,vector=%u,batch=%u,flag=%u/%u,count=%llu", v, b, batch.flag,
                                    r[at].flags, (unsigned long long)batch.count);
                return 1;
            }
        }
    }
    uint64_t count = 0;
    uintptr_t sentinel = 0, *ring = NULL;
    if (!join_read(manager + JOIN_PATH_PENDING, &count, 8) ||
        !join_read(manager + JOIN_PATH_PENDING + 8, &sentinel, 8) ||
        !join_path_ring(sentinel, count, &ring, "pending")) {
        join_path_shape_row(&rows, "%s", join_fault);
        return 1;
    }
    join_path_node *nodes = count ? calloc((size_t)count, sizeof(*nodes)) : NULL;
    uintptr_t *place = calloc(s->npath, sizeof(*place));
    unsigned char *used = count ? calloc((size_t)count, 1) : NULL;
    if ((count && (!nodes || !used)) || !place) {
        free(ring);
        free(nodes);
        free(place);
        free(used);
        return join_fail_rx(JOIN_WHY_CAPTURE, "memory");
    }
    for (uint32_t i = 0; i < count; i++) {
        nodes[i].key = join_path_owner(ring[i]);
        nodes[i].node = ring[i];
        nodes[i].order = i;
    }
    if (count) {
        qsort(nodes, (size_t)count, sizeof(*nodes), join_path_node_cmp);
    }
    /* Plan: each session member and new Agent by its owner (nodes without a portable ID: key 0, first). */
    uint32_t keyed = 0;
    while (keyed < count && !nodes[keyed].key) {
        ++keyed;
    }
    for (uint32_t i = keyed + 1; i < count; i++) {
        if (nodes[i].key == nodes[i - 1].key) {
            join_path_shape_row(&rows, "pending_duplicate,id=%016llx", (unsigned long long)nodes[i].key);
            free(ring);
            free(nodes);
            free(place);
            free(used);
            return 1;
        }
    }
    uint64_t shape_before = join_rx.path_shape;
    for (uint32_t i = 0; i < s->npath; i++) {
        if (r[i].kind < JOIN_PATH_KIND_MEMBER) {
            continue;
        }
        if (r[i].flags & JOIN_PATH_LOCAL) {
            ++join_rx.path_local;
            continue;
        }
        join_path_node *n = join_path_find(nodes + keyed, (uint32_t)count - keyed, r[i].portable);
        if (!n) {
            ++join_rx.path_missing;
            join_world_row(&missing_rows, "path side=session id=%016llx why=missing kind=%u at=%u/%u/%u",
                           (unsigned long long)r[i].portable, r[i].kind, r[i].vector, r[i].batch,
                           r[i].position);
            continue;
        }
        if (n->used) {
            join_path_shape_row(&rows, "session_duplicate,id=%016llx", (unsigned long long)r[i].portable);
            continue;
        }
        n->used = 1;
        place[i] = n->node;
    }
    for (uint32_t i = 0; i < count; i++) {
        used[nodes[i].order] = nodes[i].used;
        if (nodes[i].used) {
            continue;
        }
        ++join_rx.path_extra;
#ifdef JW_PLANT_CPPARK
        ++join_rx.path_extra;
#endif
        join_world_row(&extra_rows, "path side=joiner id=%016llx why=extra",
                       (unsigned long long)nodes[i].key);
    }
    if (strict && (join_rx.path_missing || join_rx.path_local || join_rx.path_extra ||
                   join_rx.path_shape != shape_before)) {
        free(ring);
        free(nodes);
        free(place);
        free(used);
        return 1;
    }
    /* Apply: the session's batches from the new-agent list, each cursor, then the new-agent list in the
     * session's order, the joiner's own extra Agents parked, the round-robin indices. */
    uint32_t i = 2, m = 2 + nb[0] + nb[1]; /* the batch records, the first member record */
    for (unsigned v = 0; v < 2; v++) {
        for (uint32_t b = 0; b < nb[v]; b++, i++) {
            const join_path_rec *batch = &r[i];
            uintptr_t at = begin[v] + (uintptr_t)b * JOIN_PATH_BATCH, bs = *(uintptr_t *)(at + 0x10),
                      cursor = 0;
            uint64_t placed = 0;
            for (uint32_t p = 0; p < batch->value; p++, m++) {
                uintptr_t node = place[m];
                if (!node) {
                    continue;
                }
                join_path_unlink(node);
                join_path_append(bs, node);
                ++placed;
                ++join_rx.path_members;
#ifdef JW_PLANT_CPMEMBER
                ++join_rx.path_members;
#endif
                if (p == batch->position) {
                    cursor = node;
                }
            }
            *(uint64_t *)(at + 8) = placed;
            *(volatile uint64_t *)(manager + JOIN_PATH_PENDING) -= placed;
            /* the sentinel itself when nothing was placed */
            *(uintptr_t *)(at + 0x18) = cursor ? cursor : *(uintptr_t *)(bs + 8);
        }
    }
    for (uint32_t k = m; k < s->npath; k++) {
        if (place[k]) {
            join_path_unlink(place[k]);
            join_path_append(sentinel, place[k]);
            ++join_rx.path_pending;
        }
    }
    for (uint32_t k = 0; k < count; k++) {
        if (!used[k]) { /* the extras, parked in their order */
            join_path_unlink(ring[k]);
            join_path_park(ring[k]);
            --*(volatile uint64_t *)(manager + JOIN_PATH_PENDING);
        }
    }
    for (unsigned v = 0; v < 2; v++) {
        uint64_t next = r[v].value;
#ifdef JW_PLANT_CPNEXT
        next ^= 1u;
#endif
        memcpy(manager + JOIN_PATH_NEXT + 8u * v, &next, 8);
    }
    free(ring);
    free(nodes);
    free(place);
    free(used);
    char why[96];
    if (join_path_prime(manager, why, sizeof(why))) {
        ++join_rx.path_primed;
#ifdef JW_PLANT_CPPRIME
        ++join_rx.path_primed;
#endif
    } else {
        join_path_shape_row(&rows, "prime,%s", why);
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#undef JOIN_PATH_EMPTY_RING

#ifdef X4_RUST_BRIDGE
/* A failed read can leave the count or flag indeterminate. Keep just those diagnostics with the C locals.
 * Rust receives either complete fields or the original check string, never a partially filled record. */
static int join_path_read_vector(unsigned char *manager, unsigned v, const join_path_rec *r, uintptr_t *begin,
                                 uint32_t *count, char *check) {
    uint32_t n;
    if (!join_path_vector(manager, v, begin, &n)) {
        snprintf(check, 160, "batches,vector=%u,joiner=%u,session=%u", v, n, r->batch);
        return 0;
    }
    *count = n;
    return 1;
}
static int join_path_read_batch(uintptr_t at, unsigned v, uint32_t b, const join_path_rec *r,
                                join_path_batch *out, char *check) {
    join_path_batch batch;
    if (!join_path_batch_read(at, &batch)) {
        snprintf(check, 160, "batch,vector=%u,batch=%u,flag=%u/%u,count=%llu", v, b, batch.flag, r->flags,
                 (unsigned long long)batch.count);
        return 0;
    }
    *out = batch;
    return 1;
}
#endif
