/* Join world part: CONN, WARP and LSTN: the NPCs' connections, pending warps, the order of script listeners.
 * Included by session/join/join_world.h only. */

/* ---- CONN: the NPCs' connections ---- */

/* A pilot walks to its post unless its connection to the ship's control post is connected. The joiner's load
 * creates both connections with the session's IDs but leaves a waiting ship's pairs unconnected, so such
 * ships launched late. The capture takes every NPC's connection that has a partner, and each partner's own
 * partner, by owner and ID. With native_gate_join_conn (a join default) the admission sets a joiner
 * connection's partner where it is null and the record's partner resolves. Counted in the JOIN status row
 * (conn=). */
#define JOIN_CONN_VTABLE 0x2bab2e0u /* U::Connection */
#define JOIN_CONN_NPC_VTABLE 0x2b38a48u /* U::NPC */
#define JOIN_CONN_CONTAINER 0xc0u
#define JOIN_CONN_BUCKET 0x18u
#define JOIN_CONN_BUCKETS 64u
#define JOIN_CONN_LIST_MAX 4096u
#define JOIN_CONN_NODE 0x10u /* the node's embedded connection */
#define JOIN_CONN_ID 0x08u
#define JOIN_CONN_PEER 0x10u
#define JOIN_CONN_OWNER 0x18u
static int join_conn_on;
static uint64_t join_conn_written, join_conn_equal, join_conn_missing, join_conn_conflict, join_conn_left;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/connections_warps.rs */
static int join_conn_is(const unsigned char *c) {
    uintptr_t vt = 0;
    return c && join_read(c, &vt, 8) && vt == (uintptr_t)X4P(JOIN_CONN_VTABLE);
}
static int join_conn_npc(const unsigned char *o) {
    uintptr_t vt = 0;
    return o && join_read(o, &vt, 8) && vt == (uintptr_t)X4P(JOIN_CONN_NPC_VTABLE);
}
/* Each U::Connection of a component; visit returns 0 to stop. The count, or -1 on a broken container. */
static long join_conn_walk(const unsigned char *component, int (*visit)(unsigned char *, void *), void *ctx) {
    unsigned char *c = NULL, *b = NULL, *e = NULL;
    long seen = 0;
    if (!component || !join_read(component + JOIN_CONN_CONTAINER, &c, 8)) {
        return -1;
    }
    if (!c) {
        return 0;
    }
    if (!join_read(c, &b, 8) || !join_read(c + 8, &e, 8) || !b || e < b ||
        (size_t)(e - b) % JOIN_CONN_BUCKET || (size_t)(e - b) / JOIN_CONN_BUCKET > JOIN_CONN_BUCKETS) {
        return -1;
    }
    for (unsigned char *k = b; k < e; k += JOIN_CONN_BUCKET) {
        unsigned char *head = NULL, *node = NULL;
        uint64_t size = 0, n = 0;
        if (!join_read(k, &head, 8) || !join_read(k + 8, &size, 8) || size > JOIN_CONN_LIST_MAX) {
            return -1;
        }
        if (!size) {
            continue;
        }
        if (!head || !join_read(head, &node, 8)) {
            return -1;
        }
        while (node && node != head) {
            unsigned char *conn = node + JOIN_CONN_NODE;
            if (++n > size || !join_conn_is(conn)) {
                return -1;
            }
            ++seen;
            if (visit && !visit(conn, ctx)) {
                return seen;
            }
            if (!join_read(node, &node, 8)) {
                return -1;
            }
        }
        if (node != head || n != size) {
            return -1;
        }
    }
    return seen;
}
/* A connection's owner as a portable ID (0: none) and its ID. */
static uint64_t join_conn_key(const unsigned char *conn, uint64_t *id) {
    unsigned char *owner = NULL;
    uint64_t runtime = 0;
    unsigned klass = 0;
    *id = 0;
    if (!join_conn_is(conn) || !join_read(conn + JOIN_CONN_ID, id, 8) ||
        !join_read(conn + JOIN_CONN_OWNER, &owner, 8) || !owner || !join_read(owner + 8, &runtime, 8) ||
        !runtime) {
        return 0;
    }
    return join_key(runtime, &klass);
}
typedef struct {
    join_tables *t;
    uint32_t *cap;
    int failed;
} join_conn_capture_ctx;
static int join_conn_record(join_conn_capture_ctx *c, const unsigned char *conn) {
    unsigned char *peer = NULL;
    join_conn_rec r;
    memset(&r, 0, sizeof(r));
    if (!join_read(conn + JOIN_CONN_PEER, &peer, 8) || !peer) {
        return 1;
    }
    r.owner = join_conn_key(conn, &r.id);
    r.peer_owner = join_conn_key(peer, &r.peer_id);
    if (!r.owner || !r.id || !r.peer_owner || !r.peer_id) {
        return 1;
    }
    if (!JOIN_PUSH(c->t->conn, c->t->nconn, *c->cap, r)) {
        c->failed = 1;
        return 0;
    }
    return 1;
}
static int join_conn_capture_visit(unsigned char *conn, void *p) {
    join_conn_capture_ctx *c = (join_conn_capture_ctx *)p;
    unsigned char *peer = NULL;
    if (!join_conn_record(c, conn)) {
        return 0;
    }
    if (join_read(conn + JOIN_CONN_PEER, &peer, 8) && peer && !join_conn_record(c, peer)) {
        return 0; /* the partner's own partner */
    }
    return 1;
}
static int join_conn_cmp(const void *a, const void *b) {
    const join_conn_rec *x = a, *y = b;
    if (x->owner != y->owner) {
        return x->owner < y->owner ? -1 : 1;
    }
    return x->id < y->id ? -1 : x->id > y->id;
}
static void join_capture_conn(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        if (!t->ids[i].portable) {
            continue;
        }
        unsigned char *o = join_object(t->ids[i].runtime);
        if (!join_conn_npc(o)) {
            continue;
        }
        join_conn_capture_ctx c = {t, &cap, 0};
        (void)join_conn_walk(o, join_conn_capture_visit, &c);
        if (c.failed) {
            return;
        }
    }
    if (t->nconn > 1) {
        qsort(t->conn, t->nconn, sizeof(*t->conn), join_conn_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nconn; i++) {
            if (k && !join_conn_cmp(&t->conn[k - 1], &t->conn[i])) {
                continue;
            }
            t->conn[k++] = t->conn[i];
        }
        t->nconn = k;
    }
}
typedef struct {
    uint64_t id;
    unsigned char *hit;
} join_conn_find_ctx;
static int join_conn_find_visit(unsigned char *conn, void *p) {
    join_conn_find_ctx *c = (join_conn_find_ctx *)p;
    uint64_t id = 0;
    if (join_read(conn + JOIN_CONN_ID, &id, 8) && id == c->id) {
        c->hit = conn;
        return 0;
    }
    return 1;
}
static unsigned char *join_conn_find(const join_tables *mine, uint64_t owner, uint64_t id) {
    join_conn_find_ctx c = {id, NULL};
    const uint64_t runtime = join_runtime_of(mine, owner);
    unsigned char *o = runtime ? join_object(runtime) : NULL;
    if (o) {
        (void)join_conn_walk(o, join_conn_find_visit, &c);
    }
    return c.hit;
}
static int join_conn_left_visit(unsigned char *conn, void *p) {
    unsigned char *peer = NULL;
    if (join_read(conn + JOIN_CONN_PEER, &peer, 8) && !peer) {
        ++*(uint64_t *)p;
    }
    return 1;
}
static void join_admit_conn(const join_tables *s, const join_tables *mine) {
    join_conn_written = join_conn_equal = join_conn_missing = join_conn_conflict = join_conn_left = 0;
    if (!join_conn_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nconn; i++) {
        const join_conn_rec *r = &s->conn[i];
        unsigned char *now = NULL;
        unsigned char *a = join_conn_find(mine, r->owner, r->id),
                      *b = a ? join_conn_find(mine, r->peer_owner, r->peer_id) : NULL;
        if (!a || !b || !join_read(a + JOIN_CONN_PEER, &now, 8)) {
            ++join_conn_missing;
            continue;
        }
        if (now == b) {
            ++join_conn_equal;
            continue;
        }
        if (now) {
            ++join_conn_conflict;
            continue;
        }
        if (join_poke((uintptr_t)(a + JOIN_CONN_PEER), &b, 8)) {
            ++join_conn_written;
        } else {
            ++join_conn_equal;
        }
    }
    for (uint32_t i = 0; i < mine->nids; i++) {
        unsigned char *o = mine->ids[i].portable ? join_object(mine->ids[i].runtime) : NULL;
        if (join_conn_npc(o)) {
            (void)join_conn_walk(o, join_conn_left_visit, &join_conn_left);
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- WARP: the pending warps' destinations ---- */

/* The save writes a warp's destination as a position and an angle, so the joiner's event, rebuilt from the
 * angle, held a rotation an ulp off the session's and the ship arrived turned. The capture takes the
 * destination transform of every pending WarpEvent of a keyed source, with its place among that source's
 * warps. With native_gate_join_warp (a join default) the admission writes the session's into the joiner's
 * event at the same place. A source's places are first its warps the boot event hold keeps
 * (session/join/join.h), then those still in its tree. Counted in the JOIN status row (warp=, warp_cap=). */
#define JOIN_WARP_VTABLE 0x2baa8c0u
#define JOIN_WARP_XFORM 0x20u
static int join_warp_on;
static uint64_t join_warp_written, join_warp_equal, join_warp_missing, join_warp_extra;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/connections_warps.rs */
static int join_warp_cmp(const void *a, const void *b) {
    const join_warp_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    return x->index < y->index ? -1 : x->index > y->index;
}
/* A source's pending WarpEvent at place, its due time into *time; NULL past the last; their count into *n. */
static unsigned char *join_warp_event(unsigned char *source, uint32_t place, uint32_t *n, uint64_t *time) {
    unsigned char *q = NULL, *e = NULL, *hit = NULL;
    uint64_t count = 0;
    uint32_t seen = 0;
    if (n) {
        *n = 0;
    }
    if (!source || !join_read(source + 0x20, &q, 8) || !q || !join_read(q + 0x28, &count, 8) ||
        !join_read(q + 0x20, &e, 8)) {
        return NULL;
    }
    for (uint64_t k = 0; k < count && k < 4096u && e; k++, e = join_evq_next(e)) {
        unsigned char *ev = NULL;
        uintptr_t v = 0;
        if (!join_read(e + 0x28, &ev, 8) || !ev || !join_read(ev, &v, 8)) {
            break;
        }
        if (v != (uintptr_t)X4P(JOIN_WARP_VTABLE)) {
            continue;
        }
        if (seen == place && !hit) {
            hit = ev;
            if (time && !join_read(e + 0x20, time, 8)) {
                *time = 0;
            }
        }
        ++seen;
    }
    if (n) {
        *n = seen;
    }
    return hit;
}
static void join_capture_warp(join_tables *t) {
    uint64_t count = 0;
    unsigned char *node = NULL;
    uint32_t cap = 0;
    if (!join_read(join_evq_at(JOIN_EVQ_COUNT), &count, 8) || !count ||
        !join_read(join_evq_at(JOIN_EVQ_LEFT), &node, 8)) {
        return;
    }
    for (uint64_t i = 0; i < count && i < 200000u && node; i++, node = join_evq_next(node)) {
        unsigned char *src = NULL;
        uint64_t runtime = 0;
        unsigned klass;
        uint32_t n = 0;
        if (!join_read(node + 0x28, &src, 8) || !src || !join_read(src + 8, &runtime, 8)) {
            continue;
        }
        const uint64_t key = runtime ? join_key(runtime, &klass) : 0;
        if (!key) {
            continue;
        }
        (void)join_warp_event(src, 0xffffffffu, &n, NULL);
        for (uint32_t k = 0; k < n && k < 64u; k++) {
            join_warp_rec r;
            unsigned char *xf = NULL;
            memset(&r, 0, sizeof(r));
            unsigned char *ev = join_warp_event(src, k, NULL, &r.time);
            if (!ev || !join_read(ev + JOIN_WARP_XFORM, &xf, 8) || !xf ||
                !join_read(xf, r.xform, sizeof(r.xform))) {
                continue;
            }
            r.portable = key;
            r.index = k;
            if (!JOIN_PUSH(t->warp, t->nwarp, cap, r)) {
                return;
            }
        }
    }
    if (t->nwarp > 1) {
        qsort(t->warp, t->nwarp, sizeof(*t->warp), join_warp_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nwarp; i++) {
            if (k && !join_warp_cmp(&t->warp[k - 1], &t->warp[i])) {
                continue;
            }
            t->warp[k++] = t->warp[i];
        }
        t->nwarp = k;
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* session/join/join.h: the warps the boot event hold keeps */
static unsigned char *join_bootev_warp(unsigned char *source, uint32_t place, uint32_t *n);
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/connections_warps.rs */
static void join_admit_warp(const join_tables *s, const join_tables *mine) {
    join_warp_written = join_warp_equal = join_warp_missing = join_warp_extra = 0;
    if (!join_warp_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nwarp; i++) {
        const join_warp_rec *r = &s->warp[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable)), *xf = NULL, now[0x40], *ev = NULL;
        uint32_t n = 0, held = 0, tree = 0;
        if (o) {
            (void)join_bootev_warp(o, 0xffffffffu, &held);
            (void)join_warp_event(o, 0xffffffffu, &tree, NULL);
            n = held + tree;
            ev = r->index < held ? join_bootev_warp(o, r->index, NULL)
                                 : join_warp_event(o, r->index - held, NULL, NULL);
        }
        if (o && (i + 1 == s->nwarp || s->warp[i + 1].portable != r->portable) && n > r->index + 1u) {
            join_warp_extra += n - (r->index + 1u); /* the source's last */
        }
        if (!ev || !join_read(ev + JOIN_WARP_XFORM, &xf, 8) || !xf || !join_read(xf, now, sizeof(now))) {
            ++join_warp_missing;
            continue;
        }
        if (!memcmp(now, r->xform, sizeof(now))) {
            ++join_warp_equal;
            continue;
        }
        if (join_poke((uintptr_t)xf, r->xform, sizeof(r->xform))) {
            ++join_warp_written;
        } else {
            ++join_warp_equal;
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- LSTN: the order of a source's script listeners ---- */

/* DeliverEvent hands an event to a source's listeners of its type in registration order. The session built
 * the order over time; the joiner's load registers every script's listeners anew in its own order, so another
 * handler ran first. The capture records every listener vector of a keyed source with at least two script
 * listeners, each listener by kind, owner and script hash. With native_gate_join_lstn (a join default) the
 * joiner keys its own vector the same way and writes the listeners both sides key alike into the session's
 * relative order, in the slots they hold. Counted in the JOIN status row (lstn=). */
#define JOIN_LSTN_TABLE 0x28u
#define JOIN_LSTN_ENTRY 0x28u
#define JOIN_LSTN_MAX 1024u
enum {
    JOIN_LSTN_UNMAPPED = 1u
};
static int join_lstn_on;
static uint64_t join_lstn_groups, join_lstn_written, join_lstn_equal, join_lstn_missing, join_lstn_partial,
        join_lstn_dup;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/listener_order.rs */
static int join_lstn_cmp(const void *a, const void *b) {
    const join_lstn_rec *x = a, *y = b;
    if (x->source != y->source) {
        return x->source < y->source ? -1 : 1;
    }
    if (x->type != y->type) {
        return x->type < y->type ? -1 : 1;
    }
    return x->index < y->index ? -1 : x->index > y->index;
}
static int join_lstn_table(unsigned char *o, uintptr_t v[2]) {
    uintptr_t table = 0;
    v[0] = v[1] = 0;
    return join_read(o + JOIN_LSTN_TABLE, &table, 8) && table && join_read((void *)table, v, 16) &&
           v[1] >= v[0] && !((v[1] - v[0]) % JOIN_LSTN_ENTRY) && (v[1] - v[0]) / JOIN_LSTN_ENTRY <= 1024u;
}
static int join_lstn_entry(uintptr_t p, uint32_t *type, uintptr_t lv[2]) {
    return join_read((void *)p, type, 4) && join_read((void *)(p + 8), lv, 16) && lv[1] >= lv[0] &&
           !((lv[1] - lv[0]) & 7u) && (lv[1] - lv[0]) / 8u <= JOIN_LSTN_MAX;
}
static unsigned char *join_lstn_buf[JOIN_LSTN_MAX];
static void join_capture_lstn(join_tables *t) {
    const join_engine e = join_lstn_engine();
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL;
        uintptr_t v[2];
        if (!o || !join_lstn_table(o, v)) {
            continue;
        }
        for (uintptr_t p = v[0]; p < v[1]; p += JOIN_LSTN_ENTRY) {
            uint32_t type = 0, ai = 0;
            uintptr_t lv[2];
            if (!join_lstn_entry(p, &type, lv) || (lv[1] - lv[0]) / 8u < 2u) {
                continue;
            }
            const uint32_t n = (uint32_t)((lv[1] - lv[0]) / 8u);
            if (!join_read((void *)lv[0], join_lstn_buf, (size_t)n * 8u)) {
                continue;
            }
            static join_lstn_rec rs[JOIN_LSTN_MAX];
            for (uint32_t k = 0; k < n; k++) {
                join_lstn_rec *r = &rs[k];
                memset(r, 0, sizeof(*r));
                r->source = t->ids[i].portable;
                r->type = type;
                r->index = k;
                r->kind = join_lstn_key(&e, join_lstn_buf[k], &r->owner, &r->script);
                if (!r->kind || !r->owner) {
                    r->flags = JOIN_LSTN_UNMAPPED;
                }
                if (r->kind && r->kind < 3u && r->owner) {
                    ++ai;
                }
            }
            if (ai < 2u) {
                continue;
            }
            for (uint32_t k = 0; k < n; k++) {
                if (!JOIN_PUSH(t->lstn, t->nlstn, cap, rs[k])) {
                    return;
                }
            }
        }
    }
    if (t->nlstn > 1) {
        qsort(t->lstn, t->nlstn, sizeof(*t->lstn), join_lstn_cmp);
    }
}
static int join_lstn_same(const join_lstn_rec *a, unsigned kind, uint64_t owner, uint64_t script) {
    return a->kind == kind && a->owner == owner && a->script == script;
}
/* One (source, type) group of the session's records against the joiner's vector: -1 missing, else the slots
 * written. */
static int join_lstn_apply(const join_lstn_rec *g, uint32_t ng, unsigned char *o) {
    const join_engine e = join_lstn_engine();
    uintptr_t v[2], lv[2] = {0, 0};
    int found = 0;
    if (!o || !join_lstn_table(o, v)) {
        return -1;
    }
    for (uintptr_t p = v[0]; p < v[1]; p += JOIN_LSTN_ENTRY) {
        uint32_t type = 0;
        if (join_lstn_entry(p, &type, lv) && type == g[0].type) {
            found = 1;
            break;
        }
    }
    if (!found) {
        return -1;
    }
    const uint32_t n = (uint32_t)((lv[1] - lv[0]) / 8u);
    if (!n || !join_read((void *)lv[0], join_lstn_buf, (size_t)n * 8u)) {
        return -1;
    }
    static unsigned kinds[JOIN_LSTN_MAX];
    static uint64_t owners[JOIN_LSTN_MAX], scripts[JOIN_LSTN_MAX];
    static int at_session[JOIN_LSTN_MAX];
    for (uint32_t k = 0; k < n; k++) {
        kinds[k] = join_lstn_key(&e, join_lstn_buf[k], &owners[k], &scripts[k]);
        at_session[k] = -1;
        if (!kinds[k] || !owners[k]) {
            continue;
        }
        for (uint32_t q = 0; q < ng; q++) {
            if (!g[q].flags && join_lstn_same(&g[q], kinds[k], owners[k], scripts[k])) {
                at_session[k] = (int)q;
                break;
            }
        }
    }
    for (uint32_t a = 0; a < ng; a++) {
        for (uint32_t b = a + 1u; b < ng; b++) { /* a key twice on either side: left as it is */
            if (!g[a].flags && !g[b].flags && join_lstn_same(&g[a], g[b].kind, g[b].owner, g[b].script)) {
                ++join_lstn_dup;
                return 0;
            }
        }
    }
    uint32_t common = 0, mapped = 0, session_mapped = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (kinds[k] && owners[k]) {
            ++mapped;
        }
        if (at_session[k] < 0) {
            continue;
        }
        for (uint32_t k2 = k + 1u; k2 < n; k2++) {
            if (at_session[k2] == at_session[k]) {
                ++join_lstn_dup;
                return 0;
            }
        }
        ++common;
    }
    for (uint32_t q = 0; q < ng; q++) {
        if (!g[q].flags) {
            ++session_mapped;
        }
    }
    if (common != session_mapped || common != mapped) {
        ++join_lstn_partial;
    }
    if (common < 2u) {
        return 0;
    }
    /* the common listeners' slots, in the joiner's order, take them in the session's order */
    static unsigned char *want[JOIN_LSTN_MAX];
    static uint32_t slots[JOIN_LSTN_MAX];
    uint32_t ns = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (at_session[k] >= 0) {
            slots[ns++] = k;
        }
    }
    uint32_t w = 0;
    for (uint32_t q = 0; q < ng && w < ns; q++) {
        for (uint32_t k = 0; k < n; k++) {
            if (at_session[k] == (int)q) {
                want[w++] = join_lstn_buf[k];
                break;
            }
        }
    }
    int written = 0;
    for (uint32_t s = 0; s < ns; s++) {
        if (want[s] == join_lstn_buf[slots[s]]) {
            continue;
        }
        if (join_poke(lv[0] + 8u * slots[s], &want[s], 8)) {
            ++written;
        }
    }
    return written;
}
static void join_admit_lstn(const join_tables *s, const join_tables *mine) {
    join_lstn_groups = join_lstn_written = join_lstn_equal = join_lstn_missing = join_lstn_partial =
            join_lstn_dup = 0;
    if (!join_lstn_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nlstn;) {
        uint32_t j = i + 1u;
        while (j < s->nlstn && s->lstn[j].source == s->lstn[i].source && s->lstn[j].type == s->lstn[i].type) {
            ++j;
        }
        ++join_lstn_groups;
        const int w =
                join_lstn_apply(&s->lstn[i], j - i, join_object(join_runtime_of(mine, s->lstn[i].source)));
        if (w < 0) {
            ++join_lstn_missing;
        } else if (w) {
            ++join_lstn_written;
        } else {
            ++join_lstn_equal;
        }
        i = j;
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
