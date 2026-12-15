#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/c_api.rs (constants) */
#define JOIN_ROUTE_FORCE_AT 16u
#endif
/* A ROUTE head's forced reference (native_gate_join_forced_ref; 0 without one). Both builds: tests read it. */
static inline uint64_t join_route_forced(const join_route_rec *h) {
    uint64_t key;
    memcpy(&key, h->data + JOIN_ROUTE_FORCE_AT, 8);
    return key;
}
#ifndef X4MP_RUST_JOIN_WORLD
/* Join world part: ROUTE (version 7), PARAM and DOCK (version 8). Included by session/join/join_world.h only.
 */

/* ---- ROUTE (version 7) ---- */

/* An Agent's applied and pending waypoints, which a load turns into a pending re-target, with the Agent's IDs
 * and the bytes it derives from the first waypoint; every ID as a portable ID. The joiner rebuilds both
 * vectors through X4's own clear and push_back, so their memory and the waypoint registrations are X4's. */
#define JOIN_ROUTE_POINT_VT 0x2c4f578u /* U::Path::FlightPoint */
#define JOIN_ROUTE_NAV_VT 0x2ae9380u /* U::NavPoint, a FlightPoint's sub-point */
#define JOIN_ROUTE_SUBPOINT 0x68u
#define JOIN_ROUTE_SUBSIZE 0x60u
/* the C twin's only */
#define JOIN_ROUTE_CLEAR 0xf169e0u /* vector<FlightPoint>::clear */
/* vector<FlightPoint>::push_back: it copy-constructs and grows */
#define JOIN_ROUTE_PUSH 0xe89ed0u
#define JOIN_ROUTE_F70 0xf70u
/* The active reference (+0xf48) and the forced one are distinct: a step can choose a new reference with the
 * override even with no new waypoint. native_gate_join_forced_ref carries it in the ROUTE head. */
#define JOIN_AGENT_FORCED_REF 0xf50u
/* in Rust: session/join/join_world/state.rs */
static int join_forced_ref_on;
/* in Rust: x4 facts (port_tail_join.facts), read by c_api.rs route_id_at */
static const uint16_t join_route_ids_at[4] = {0xef8, 0xf08, 0xf48, 0xf60};
/* in Rust: x4 facts (port_tail_join.facts), read by c_api.rs route_byte_at */
static const uint16_t join_route_bytes_at[6] = {0xf5c, 0xf5d, 0xf74, 0xf75, 0xf76, 0xf7b};
/* in Rust: session/join/join_world/route_capture.rs, shapes_flight.rs */
/* A point's carried bytes from an entry and its sub-point (NULL without one); +0x7f is carried as 0. */
static void join_route_pack(const unsigned char *entry, const unsigned char *sub,
                            unsigned char data[JOIN_ROUTE_DATA]) {
    memset(data, 0, JOIN_ROUTE_DATA);
    memcpy(data, entry + 0x20, 0x48);
    memcpy(data + 0x48, entry + 0x70, 0x20);
    data[0x48 + 0xf] = 0;
    if (sub) {
        memcpy(data + 0x68, sub + 0x20, 0x40);
    }
}
static uint16_t join_route_count(const join_route_rec *h, unsigned list) {
    uint16_t n;
    memcpy(&n, h->data + 2 * list, 2);
    return n;
}
/* in Rust: session/join/join_world/shapes_flight.rs */
/* ROUTE: one head per AGENT record, in its order, each followed by exactly its points (none for a head
 * flagged other); unused fields 0, a reference without a portable ID 0. */
static int join_route_shape(const join_agent_rec *a, uint32_t na, const join_route_rec *r, uint32_t nr) {
    static const unsigned char zero[JOIN_ROUTE_DATA];
    uint32_t j = 0;
    for (uint32_t i = 0; i < na; i++) {
        if (j >= nr) {
            return 0;
        }
        const join_route_rec *h = &r[j++];
        const uint16_t n[2] = {join_route_count(h, 0), join_route_count(h, 1)};
        /* every head carries the forced reference, or none (native_gate_join_forced_ref) */
        const uint32_t forced = h->flags & JOIN_ROUTE_FORCED;
        const uint32_t allowed = JOIN_ROUTE_UNMAPPED | JOIN_ROUTE_OTHER | JOIN_ROUTE_LINEAR |
                                 (forced ? (JOIN_ROUTE_FORCED | JOIN_ROUTE_FORCE_UNMAPPED) : 0u);
        if (h->portable != a[i].portable || h->kind != JOIN_ROUTE_HEAD || h->list || h->index ||
            h->reserved || forced != (r->flags & JOIN_ROUTE_FORCED) || (h->flags & ~allowed) ||
            (!(h->flags & JOIN_ROUTE_LINEAR) && (h->ref[0] || (h->flags & 1u))) ||
            ((!forced || (h->flags & JOIN_ROUTE_FORCE_UNMAPPED)) && join_route_forced(h)) ||
            n[0] != a[i].waypoints || n[1] != a[i].pending || h->data[10] || h->data[11] ||
            memcmp(h->data + JOIN_ROUTE_FORCE_AT + 8, zero, JOIN_ROUTE_DATA - JOIN_ROUTE_FORCE_AT - 8)) {
            return 0;
        }
        for (unsigned s = 0; s < JOIN_ROUTE_REFS; s++) {
            if (h->ref[s] && (h->flags >> s & 1u)) {
                return 0;
            }
        }
        if (h->flags & JOIN_ROUTE_OTHER) {
            continue;
        }
        if (n[0] > JOIN_ROUTE_POINTS || n[1] > JOIN_ROUTE_POINTS) {
            return 0;
        }
        for (unsigned list = 0; list < 2; list++) {
            for (uint32_t k = 0; k < n[list]; k++) {
                if (j >= nr) {
                    return 0;
                }
                const join_route_rec *p = &r[j++];
                if (p->portable != h->portable || p->kind != JOIN_ROUTE_POINT || p->list != list ||
                    p->index != k || p->reserved ||
                    (p->flags & ~(3u | JOIN_ROUTE_SUB | JOIN_ROUTE_CONN | JOIN_ROUTE_SUB_CONN)) ||
                    p->ref[2] || p->ref[3] || p->ref[4] || p->data[0x48 + 0xf] ||
                    (p->ref[0] && (p->flags & 1u)) || (p->ref[1] && (p->flags & 2u))) {
                    return 0;
                }
                if (!(p->flags & JOIN_ROUTE_SUB) && (p->ref[1] || (p->flags & (2u | JOIN_ROUTE_SUB_CONN)) ||
                                                     memcmp(p->data + 0x68, zero, 0x40))) {
                    return 0;
                }
            }
        }
    }
    return j == nr;
}
/* in Rust: session/join/join_world/route_capture.rs */
static int join_route_cmp(const void *a, const void *b) {
    const join_route_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    if (x->kind != y->kind) {
        return x->kind < y->kind ? -1 : 1;
    }
    if (x->list != y->list) {
        return x->list < y->list ? -1 : 1;
    }
    return x->index < y->index ? -1 : x->index > y->index;
}
/* The saver: a runtime ID as a portable ID; flags bit slot when it has none. */
static uint64_t join_route_portable(uint64_t runtime, uint32_t *flags, unsigned slot) {
    unsigned klass;
    uint64_t portable = runtime ? join_key(runtime, &klass) : 0;
    if (runtime && !portable) {
        *flags |= 1u << slot;
    }
    return portable;
}
/* One entry of a vector and its sub-point (*sub 0 without one): 0 unreadable, -1 not the FlightPoint or
 * NavPoint the record carries. */
static int join_route_entry(uintptr_t at, unsigned char entry[JOIN_AGENT_WAYPOINT],
                            unsigned char sub[JOIN_ROUTE_SUBSIZE], uintptr_t *subp) {
    uintptr_t vtable = 0;
    *subp = 0;
    if (!join_read((void *)at, entry, JOIN_AGENT_WAYPOINT)) {
        return 0;
    }
    memcpy(&vtable, entry, 8);
    memcpy(subp, entry + JOIN_ROUTE_SUBPOINT, 8);
    if (vtable != (uintptr_t)X4P(JOIN_ROUTE_POINT_VT)) {
        return -1;
    }
    if (*subp) {
        if (!join_read((void *)*subp, sub, JOIN_ROUTE_SUBSIZE)) {
            return 0;
        }
        memcpy(&vtable, sub, 8);
        if (vtable != (uintptr_t)X4P(JOIN_ROUTE_NAV_VT)) {
            return -1;
        }
    }
    return 1;
}
/* in Rust: session/join/join_world/state.rs */
/* The saver: an Agent's ROUTE head and points (linear: its model is linear; word: the model's SetState
 * word). 0 with join_fault. The points' scratch stays C (the Rust saver reaches it by import). */
static join_route_rec join_route_points[2 * JOIN_ROUTE_POINTS];
/* in Rust: session/join/join_world/route_capture.rs */
static int join_capture_route(join_tables *t, const unsigned char *agent, uint64_t portable, int linear,
                              uint64_t word, uint32_t *cap) {
    join_route_rec h;
    memset(&h, 0, sizeof(h));
    h.portable = portable;
    h.kind = JOIN_ROUTE_HEAD;
    uintptr_t v[2][3];
    uint64_t n[2], room = 0;
    uint32_t np = 0;
    if (!join_flight_vector(agent + JOIN_AGENT_WAYPOINTS, JOIN_AGENT_WAYPOINT, v[0], &n[0], &room) ||
        !join_flight_vector(agent + JOIN_AGENT_PENDING, JOIN_AGENT_WAYPOINT, v[1], &n[1], &room) ||
        n[0] > 0xffffu || n[1] > 0xffffu) {
        return join_note("route,id=%llx,check=vectors", (unsigned long long)portable);
    }
    if (linear) {
        h.flags |= JOIN_ROUTE_LINEAR;
        h.ref[0] = join_route_portable(word, &h.flags, 0);
    }
    if (join_forced_ref_on) {
        uint64_t id;
        if (!join_read(agent + JOIN_AGENT_FORCED_REF, &id, 8)) {
            return join_note("route,id=%llx,check=forced", (unsigned long long)portable);
        }
        h.flags |= JOIN_ROUTE_FORCED;
        const uint64_t key = join_route_portable(id, &h.flags, JOIN_ROUTE_FORCE_BIT);
        memcpy(h.data + JOIN_ROUTE_FORCE_AT, &key, 8);
    }
    for (unsigned i = 0; i < 4; i++) {
        uint64_t id = 0;
        if (!join_read(agent + join_route_ids_at[i], &id, 8)) {
            return join_note("route,id=%llx,check=ids", (unsigned long long)portable);
        }
        h.ref[1 + i] = join_route_portable(id, &h.flags, 1 + i);
    }
    const uint16_t lengths[2] = {(uint16_t)n[0], (uint16_t)n[1]};
    memcpy(h.data, lengths, 4);
    for (unsigned i = 0; i < 6; i++) {
        if (!join_read(agent + join_route_bytes_at[i], h.data + 4 + i, 1)) {
            return join_note("route,id=%llx,check=bytes", (unsigned long long)portable);
        }
    }
    if (!join_read(agent + JOIN_ROUTE_F70, h.data + 12, 4)) {
        return join_note("route,id=%llx,check=bytes", (unsigned long long)portable);
    }
    if (n[0] > JOIN_ROUTE_POINTS || n[1] > JOIN_ROUTE_POINTS) {
        h.flags |= JOIN_ROUTE_OTHER;
    }
    for (unsigned list = 0; list < 2 && !(h.flags & JOIN_ROUTE_OTHER); list++) {
        for (uint64_t k = 0; k < n[list]; k++) {
            unsigned char entry[JOIN_AGENT_WAYPOINT], sub[JOIN_ROUTE_SUBSIZE];
            uintptr_t subp = 0;
            uint64_t id = 0, connection = 0;
            int got = join_route_entry(v[list][0] + (uintptr_t)k * JOIN_AGENT_WAYPOINT, entry, sub, &subp);
            if (!got) {
                return join_note("route,id=%llx,check=entry,list=%u,index=%llu", (unsigned long long)portable,
                                 list, (unsigned long long)k);
            }
            if (got < 0) {
                h.flags |= JOIN_ROUTE_OTHER;
                break;
            }
            join_route_rec *p = &join_route_points[np++];
            memset(p, 0, sizeof(*p));
            p->portable = portable;
            p->kind = JOIN_ROUTE_POINT;
            p->list = (uint16_t)list;
            p->index = (uint16_t)k;
            memcpy(&id, entry + 0x10, 8);
            p->ref[0] = join_route_portable(id, &p->flags, 0);
            memcpy(&connection, entry + 0x18, 8);
            if (connection) {
                p->flags |= JOIN_ROUTE_CONN;
            }
            if (subp) {
                p->flags |= JOIN_ROUTE_SUB;
                memcpy(&id, sub + 0x10, 8);
                p->ref[1] = join_route_portable(id, &p->flags, 1);
                memcpy(&connection, sub + 0x18, 8);
                if (connection) {
                    p->flags |= JOIN_ROUTE_SUB_CONN;
                }
            }
            join_route_pack(entry, subp ? sub : NULL, p->data);
        }
    }
    if (h.flags & JOIN_ROUTE_OTHER) {
        np = 0;
    }
    if (!JOIN_PUSH(t->route, t->nroute, *cap, h)) {
        return join_note("memory");
    }
    for (uint32_t k = 0; k < np; k++) {
        if (!JOIN_PUSH(t->route, t->nroute, *cap, join_route_points[k])) {
            return join_note("memory");
        }
    }
    return 1;
}

/* ---- PARAM and DOCK (version 8) ---- */

/* PARAM: the Agent's three flight parameter slots by role. The linear step turns by the rates of the Agent's
 * own slot, which X4 passes in registers. DOCK: a dock or undock controller's poses, velocities, start time
 * and animation, all of which the save rounds. */
#define JOIN_PARAM_STRIDE 0x1a0u /* the read and write slots, one stride per selector */
#define JOIN_PARAM_OWN 0x340u /* the Agent's own copy, the third slot */
#define JOIN_PARAM_SPAN 0x19cu /* what the engine's slot copy copies */
#define JOIN_PARAM_OBJECT 0x140u /* the flight parameter object */
#define JOIN_PARAM_VECTOR 0x160u
#define JOIN_PARAM_ID 0x170u
#define JOIN_PARAM_TIME 0x178u
#define JOIN_PARAM_TAIL 0x180u
#define JOIN_PARAM_TAIL_LEN 0x1cu
#define JOIN_PARAM_TURN 0x38u /* the turn rates, three floats */
#define JOIN_PARAM_READ_INDEX 0x38f4ee4u /* g_PathingStateBufferIndex */
#define JOIN_PARAM_WRITE_INDEX 0x2f4b6f4u /* g_PathingStateBufferIndex2 */
#define JOIN_PARAMB_VECTOR 0x140u /* a record's slot block: object, vector, portable ID, time, tail, four 0 */
#define JOIN_PARAMB_ID 0x150u
#define JOIN_PARAMB_TIME 0x158u
#define JOIN_PARAMB_TAIL 0x160u
#define JOIN_PARAMB_PAD 0x17cu
#endif
_Static_assert(JOIN_PARAMB_TAIL + JOIN_PARAM_TAIL_LEN == JOIN_PARAMB_PAD &&
                       JOIN_PARAMB_PAD + 4u == JOIN_PARAM_SLOT,
               "PARAM slot block");
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/c_api.rs (PARAM_ROLES) */
static const char *const join_param_roles[JOIN_PARAM_ROLES] = {"read", "write", "own"};
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/route_capture.rs */
/* The pathing selectors, which X4 flips each frame with a step: 0 unless one is 0 and the other 1. */
static int join_param_selectors(unsigned *read, unsigned *write) {
    uint32_t r = 2, w = 2;
    if (!join_read(X4P(JOIN_PARAM_READ_INDEX), &r, 4) || !join_read(X4P(JOIN_PARAM_WRITE_INDEX), &w, 4) ||
        r > 1u || w > 1u || r + w != 1u) {
        return 0;
    }
    *read = r;
    *write = w;
    return 1;
}
static unsigned join_param_offset(unsigned role, unsigned read, unsigned write) {
    return role == 0 ? read * JOIN_PARAM_STRIDE : role == 1 ? write * JOIN_PARAM_STRIDE : JOIN_PARAM_OWN;
}
/* Padding and a per-process cache inside the flight parameter object: carried as 0; the joiner keeps its own.
 */
static const struct {
    unsigned at, len;
} join_param_padding[] = {{0x5c, 4}, {0xe9, 3}, {0xf0, 16}, {0x13c, 4}};
static void join_param_pad_copy(unsigned char *to, const unsigned char *from) {
    for (unsigned i = 0; i < sizeof(join_param_padding) / sizeof(*join_param_padding); i++) {
        if (from) {
            memcpy(to + join_param_padding[i].at, from + join_param_padding[i].at, join_param_padding[i].len);
        } else {
            memset(to + join_param_padding[i].at, 0, join_param_padding[i].len);
        }
    }
}
/* A slot's carried bytes as a record's block, with id where the block holds it. */
static void join_param_pack(const unsigned char *slot, uint64_t id, unsigned char block[JOIN_PARAM_SLOT]) {
    memset(block, 0, JOIN_PARAM_SLOT);
    memcpy(block, slot, JOIN_PARAM_OBJECT);
    join_param_pad_copy(block, NULL);
    memcpy(block + JOIN_PARAMB_VECTOR, slot + JOIN_PARAM_VECTOR, 16);
    memcpy(block + JOIN_PARAMB_ID, &id, 8);
    memcpy(block + JOIN_PARAMB_TIME, slot + JOIN_PARAM_TIME, 8);
    memcpy(block + JOIN_PARAMB_TAIL, slot + JOIN_PARAM_TAIL, JOIN_PARAM_TAIL_LEN);
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/shapes_flight.rs */
/* PARAM: exactly one record per AGENT record, in its order; reserved, unused flags and each block's pad 0, an
 * unmapped ID 0. */
static int join_param_shape(const join_agent_rec *a, uint32_t na, const join_param_rec *p, uint32_t np) {
    if (np != na) {
        return 0;
    }
    for (uint32_t i = 0; i < np; i++) {
        if (p[i].portable != a[i].portable || p[i].reserved || (p[i].flags & ~7u)) {
            return 0;
        }
        for (unsigned r = 0; r < JOIN_PARAM_ROLES; r++) {
            uint64_t id;
            uint32_t pad;
            memcpy(&id, p[i].slot[r] + JOIN_PARAMB_ID, 8);
            memcpy(&pad, p[i].slot[r] + JOIN_PARAMB_PAD, 4);
            if (pad || (id && (p[i].flags >> r & 1u))) {
                return 0;
            }
        }
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/route_capture.rs */
static int join_param_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_param_rec *)a)->portable, y = ((const join_param_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
/* The saver: an Agent's three slots by role, its runtime ID field as a portable ID. 0 with join_fault. */
static int join_capture_param(join_tables *t, const unsigned char *agent, uint64_t portable, uint32_t *cap) {
    join_param_rec r;
    unsigned read = 0, write = 0;
    unsigned char slot[JOIN_PARAM_SPAN];
    memset(&r, 0, sizeof(r));
    r.portable = portable;
    if (!join_param_selectors(&read, &write)) {
        return join_note("param,id=%llx,check=selectors", (unsigned long long)portable);
    }
    for (unsigned role = 0; role < JOIN_PARAM_ROLES; role++) {
        uint64_t id = 0;
        if (!join_read(agent + join_param_offset(role, read, write), slot, sizeof(slot))) {
            return join_note("param,id=%llx,role=%s", (unsigned long long)portable, join_param_roles[role]);
        }
        memcpy(&id, slot + JOIN_PARAM_ID, 8);
        join_param_pack(slot, join_route_portable(id, &r.flags, role), r.slot[role]);
    }
    return JOIN_PUSH(t->param, t->nparam, *cap, r) ? 1 : join_note("memory");
}
static int join_dock_kind(uint32_t kind) {
    return kind == DOCK_CONTROLLER_VTABLE || kind == UNDOCK_CONTROLLER_VTABLE;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/shapes_flight.rs */
/* DOCK records of a dock or undock controller; unused fields 0 (an undock controller's second option and
 * vectors 8..13). */
static int join_dock_shape(const join_dock_rec *d, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (!d[i].portable || !join_dock_kind(d[i].kind) || d[i].flags || d[i].reserved ||
            d[i].option[0] > 1u || d[i].option[1] > 1u) {
            return 0;
        }
        if (d[i].kind == UNDOCK_CONTROLLER_VTABLE) {
            if (d[i].option[1]) {
                return 0;
            }
            for (unsigned k = 8u * 3u; k < JOIN_DOCK_VECTORS * 3u; k++) {
                if (d[i].xyz[k]) {
                    return 0;
                }
            }
        }
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/route_capture.rs */
/* A vector's place in a dock controller: 0..3 at +0x20, the rest from +0x80 (a dock controller's 12 and 13
 * at +0x100). */
static unsigned join_dock_at(unsigned k) {
    return k < 4u ? 0x20u + 16u * k : 0x80u + 16u * (k - 4u);
}
/* A dock or undock controller's census fields (determinism/flight/dock.h dock_controller_state) into r, its
 * portable ID kept. 0: unreadable, not the object's, or an option byte past 1. */
static int join_dock_read(const unsigned char *controller, const unsigned char *object, uint32_t kind,
                          join_dock_rec *r) {
    unsigned char *owner = NULL;
    const int undock = kind == UNDOCK_CONTROLLER_VTABLE;
    const unsigned vectors = undock ? 8u : JOIN_DOCK_VECTORS;
    uint64_t portable = r->portable;
    memset(r, 0, sizeof(*r));
    r->portable = portable;
    r->kind = kind;
    if (!join_read(controller + 0x70, &owner, 8) || owner != object ||
        !join_read(controller + 0x60, &r->time, 8) ||
        !join_read(controller + (undock ? 0xc0u : 0x120u), &r->animation, 4) ||
        !join_read(controller + (undock ? 0xc4u : 0x124u), r->option, undock ? 1u : 2u) ||
        r->option[0] > 1u || r->option[1] > 1u) {
        return 0;
    }
    for (unsigned k = 0; k < vectors; k++) {
        if (!join_read(controller + join_dock_at(k), r->xyz + 3 * k, 12)) {
            return 0;
        }
    }
    return 1;
}
static int join_dock_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_dock_rec *)a)->portable, y = ((const join_dock_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
#endif /* X4MP_RUST_JOIN_WORLD */
