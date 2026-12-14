/* Join world part: GRAVD, GRAVB and VIEWL (version 13). Included by session/join/join_world.h only. */

/* ---- GRAVD: the cached parents of ships (version 13) ---- */

/* Every ship's cached parent in both views of the view cache. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/radar_views.rs */
static int join_is_ship_vt(uintptr_t vt) {
    static const uint32_t ships[] = {0x2b7feb8u /* ShipSmall */, 0x2b82440u /* ShipMedium */,
                                     0x2b9bff8u /* ShipLarge */, 0x2b99a88u /* ShipExtraLarge */,
                                     0x2b7d738u /* ShipExtraSmall */};
    for (unsigned i = 0; i < sizeof(ships) / sizeof(*ships); i++) {
        if (vt == (uintptr_t)X4P(ships[i])) {
            return 1;
        }
    }
    return 0;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/shapes_census.rs */
static int join_gravd_cmp(const void *a, const void *b) {
    const join_gravd_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    return x->rel < y->rel ? -1 : x->rel > y->rel;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/radar_views.rs */
static void join_capture_gravd(join_tables *t) {
    const uint32_t cur = join_view_index();
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *object = join_object(t->ids[i].runtime);
        uintptr_t vt = 0;
        if (!object || !join_read(object, &vt, 8) || !join_is_ship_vt(vt)) {
            continue;
        }
        for (uint32_t rel = 0; rel < 2u; rel++) {
            join_gravd_rec r;
            memset(&r, 0, sizeof(r));
            unsigned char *parent = NULL;
            uint64_t runtime = 0;
            unsigned klass;
            r.portable = t->ids[i].portable;
            r.rel = rel;
            if (!join_read(object + JOIN_VIEW_SLOTS + (size_t)(cur ^ rel) * 0x80u, &parent, 8)) {
                continue;
            }
            if (!parent) {
                r.flags = JOIN_GRAVD_NONE;
            } else if (!join_read(parent + 8, &runtime, 8) || !runtime ||
                       !(r.parent = join_key(runtime, &klass))) {
                r.flags = JOIN_GRAVD_UNMAPPED;
            }
            if (!JOIN_PUSH(t->gravd, t->ngravd, cap, r)) {
                return;
            }
        }
    }
    if (t->ngravd > 1) {
        qsort(t->gravd, t->ngravd, sizeof(*t->gravd), join_gravd_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- GRAVB: the radar's mapped bounds maps (version 13) ---- */

/* After a load the joiner's three mapped bounds maps are empty, and its Gravidar refills them a few sectors a
 * step, posting MappedBoundsChangedEvent to the player for each. GRAVB carries the maps by role (the read and
 * write buffers by their selectors, the base); the admission inserts each entry through the map's own
 * operator[] and writes x, y, r. Tree map: header +8 root, +0x20 leftmost, +0x28 size; node +0 parent, +8
 * left, +0x10 right, +0x20 the ID, +0x28 x, y, r. */
#define JOIN_GRAVB_MAPS 0x6e10u /* the two buffers, 0x40 bytes each */
#define JOIN_GRAVB_BASE 0x6e90u
#define JOIN_GRAVB_INSERT 0x10beb90u
#define JOIN_GRAVB_MAX 4096u
static uint64_t join_gravb_written, join_gravb_equal, join_gravb_missing, join_gravb_unmapped;
static void *join_gravb_insert_native(void *map, uint64_t *key) {
    return ((void *(*)(void *, uint64_t *))(void *)(X4P(JOIN_GRAVB_INSERT)))(map, key);
}
static void *(*join_gravb_insert)(void *, uint64_t *) = join_gravb_insert_native;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/radar_views.rs */
/* The in-order successor of a node (NULL on a fault; the header at the end). */
static unsigned char *join_gravb_next(unsigned char *head, unsigned char *node) {
    unsigned char *next = NULL;
    if (join_read(node + 0x10, &next, 8) && next) { /* the right subtree's leftmost */
        node = next;
        for (unsigned d = 0; d < 64u && join_read(node + 8, &next, 8) && next; d++) {
            node = next;
        }
        return node;
    }
    for (unsigned d = 0; d < 64u; d++) { /* up while coming from the right */
        unsigned char *parent = NULL, *right = NULL;
        if (!join_read(node, &parent, 8) || !parent) {
            return NULL;
        }
        if (parent == head || !join_read(parent + 0x10, &right, 8) || right != node) {
            return parent;
        }
        node = parent;
    }
    return NULL;
}
/* The three maps by role, or 0 when the worker or a selector cannot be read. */
static int join_gravb_maps(unsigned char *maps[JOIN_GRAVB_ROLES]) {
    unsigned char *w = join_grav_worker();
    uint32_t rsel = 0, wsel = 0;
    if (!w || !join_read(X4P(JOIN_GRAVB_READ), &rsel, 4) || !join_read(X4P(JOIN_GRAVB_WRITE), &wsel, 4) ||
        rsel > 1u || wsel > 1u) {
        return 0;
    }
    maps[0] = w + JOIN_GRAVB_MAPS + 0x40u * rsel;
    maps[1] = w + JOIN_GRAVB_MAPS + 0x40u * wsel;
    maps[2] = w + JOIN_GRAVB_BASE;
    return 1;
}
static int join_gravb_cmp(const void *a, const void *b) {
    const join_gravb_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    return x->role < y->role ? -1 : x->role > y->role;
}
static void join_capture_gravb(join_tables *t) {
    unsigned char *maps[JOIN_GRAVB_ROLES];
    uint32_t cap = 0;
    join_gravb_unmapped = 0;
    if (!join_gravb_maps(maps)) {
        return;
    }
    for (uint32_t role = 0; role < JOIN_GRAVB_ROLES; role++) {
        unsigned char *head = maps[role], *node = NULL;
        uint64_t size = 0;
        if (!join_read(head + 0x28, &size, 8) || !join_read(head + 0x20, &node, 8) || size > JOIN_GRAVB_MAX) {
            continue;
        }
        for (uint64_t k = 0; k < size && node && node != head; k++, node = join_gravb_next(head, node)) {
            join_gravb_rec r;
            uint64_t key = 0;
            unsigned klass;
            memset(&r, 0, sizeof(r));
            if (!join_read(node + 0x20, &key, 8) || !join_read(node + 0x28, r.v, 12)) {
                break;
            }
            r.role = role;
            r.portable = key ? join_key(key, &klass) : 0;
            if (!r.portable) {
                ++join_gravb_unmapped;
                continue;
            }
            if (!JOIN_PUSH(t->gravb, t->ngravb, cap, r)) {
                return;
            }
        }
    }
    if (t->ngravb > 1) {
        qsort(t->gravb, t->ngravb, sizeof(*t->gravb), join_gravb_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->ngravb; i++) {
            if (k && !join_gravb_cmp(&t->gravb[k - 1], &t->gravb[i])) {
                continue;
            }
            t->gravb[k++] = t->gravb[i];
        }
        t->ngravb = k;
    }
}
static void join_admit_gravb(const join_tables *s, const join_tables *mine) {
    unsigned char *maps[JOIN_GRAVB_ROLES];
    join_gravb_written = join_gravb_equal = join_gravb_missing = 0;
    if (!s->ngravb) {
        return;
    }
    if (!join_gravb_maps(maps)) {
        join_gravb_missing += s->ngravb;
        return;
    }
    for (uint32_t i = 0; i < s->ngravb; i++) {
        const join_gravb_rec *r = &s->gravb[i];
        uint64_t runtime = join_runtime_of(mine, r->portable);
        uint32_t own[3];
        unsigned char *v = runtime ? join_gravb_insert(maps[r->role], &runtime) : NULL;
        if (!v) {
            ++join_gravb_missing;
            continue;
        }
        if (join_read(v, own, 12) && !memcmp(own, r->v, 12)) {
            ++join_gravb_equal;
            continue;
        }
        if (join_poke((uintptr_t)v, r->v, 12)) {
            ++join_gravb_written;
        } else {
            ++join_gravb_equal;
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- VIEWL: the live view and player view flags (version 13) ---- */

/* An object's live view and player view flags and the registrations its enter handlers make. The radar posts
 * the enter and leave events only on a change, so a joiner never gets them for an object already in view at
 * T. VIEWL carries the flags of every object of the handler family with either set. With
 * native_gate_join_viewl (a join default) the admission runs the object's own enter or leave handler where
 * the joiner's flag differs, at T's game time. Status viewl=on:entered:left:equal:other:missing. */
#define JOIN_VIEWL_FLAGS 0x3c8u
#define JOIN_VIEWL_SLOT 0xbb8u /* entered live view; +8 left, +0x18 entered player view, +0x20 left */
#define JOIN_VIEWL_BASE 0x6d1020u
static int join_viewl_on;
static uint64_t join_viewl_entered, join_viewl_left, join_viewl_equal, join_viewl_other, join_viewl_missing;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/radar_views.rs */
/* The object's vtable when it is of the handler family (its slot JOIN_VIEWL_SLOT the base handler), else
 * NULL. */
static uintptr_t *join_viewl_vtable(unsigned char *object) {
    uintptr_t *vt = NULL, fn = 0;
    if (!object || !join_read(object, &vt, 8) || !vt || (uintptr_t)vt < (uintptr_t)image ||
        X4R((uintptr_t)vt) >= JOIN_FLIGHT_IMAGE ||
        !join_read((unsigned char *)vt + JOIN_VIEWL_SLOT, &fn, 8) || fn != (uintptr_t)X4P(JOIN_VIEWL_BASE)) {
        return NULL;
    }
    return vt;
}
static int join_viewl_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_viewl_rec *)a)->portable, y = ((const join_viewl_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_viewl(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *object = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, f[2] = {0, 0};
        if (!join_viewl_vtable(object) || !join_read(object + JOIN_VIEWL_FLAGS, f, 2) || !(f[0] | f[1]) ||
            f[0] > 1u || f[1] > 1u) {
            continue;
        }
        join_viewl_rec r;
        memset(&r, 0, sizeof(r));
        r.portable = t->ids[i].portable;
        r.live = f[0];
        r.player = f[1];
        if (!JOIN_PUSH(t->viewl, t->nviewl, cap, r)) {
            return;
        }
    }
    if (t->nviewl > 1) {
        qsort(t->viewl, t->nviewl, sizeof(*t->viewl), join_viewl_cmp);
    }
}
static void join_viewl_call(uintptr_t *vt, unsigned slot, unsigned char *object, double time) {
    uintptr_t fn = 0;
    if (join_read((unsigned char *)vt + slot, &fn, 8) && fn >= (uintptr_t)image &&
        X4R(fn) < JOIN_FLIGHT_IMAGE) {
        ((void (*)(void *, void *, double))(void *)fn)(object, object, time);
    }
}
/* One object to the session's flags (want), entering before leaving each view. */
static void join_viewl_apply(unsigned char *object, uintptr_t *vt, const unsigned char want[2], double time) {
    unsigned char have[2] = {0, 0};
    if (!join_read(object + JOIN_VIEWL_FLAGS, have, 2)) {
        ++join_viewl_missing;
        return;
    }
    if (have[0] > 1u || have[1] > 1u) {
        ++join_viewl_other;
        return;
    }
    if (have[0] == want[0] && have[1] == want[1]) {
        ++join_viewl_equal;
        return;
    }
    if (want[0] != have[0]) {
        join_viewl_call(vt, JOIN_VIEWL_SLOT + (want[0] ? 0u : 8u), object, time);
        if (want[0]) {
            ++join_viewl_entered;
        } else {
            ++join_viewl_left;
        }
    }
    if (want[1] != have[1]) {
        join_viewl_call(vt, JOIN_VIEWL_SLOT + (want[1] ? 0x18u : 0x20u), object, time);
        if (want[1]) {
            ++join_viewl_entered;
        } else {
            ++join_viewl_left;
        }
    }
}
/* The session's objects in portable ID order (the registrations the handlers make follow it), then the
 * joiner's own flags that the session does not have, left in its ID table's order. */
static void join_admit_viewl(const join_tables *s, const join_tables *mine) {
    double time = 0;
    memcpy(&time, &s->gate.game, 8);
    join_viewl_entered = join_viewl_left = join_viewl_equal = join_viewl_other = join_viewl_missing = 0;
    if (!join_viewl_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nviewl; i++) {
        unsigned char *object = join_object(join_runtime_of(mine, s->viewl[i].portable));
        uintptr_t *vt = join_viewl_vtable(object);
        const unsigned char want[2] = {s->viewl[i].live, s->viewl[i].player};
        if (!vt) {
            ++join_viewl_missing;
            continue;
        }
        join_viewl_apply(object, vt, want, time);
    }
    for (uint32_t i = 0; i < mine->nids; i++) {
        unsigned char *object = mine->ids[i].portable ? join_object(mine->ids[i].runtime) : NULL,
                      have[2] = {0, 0};
        uintptr_t *vt = join_viewl_vtable(object);
        if (!vt || !join_read(object + JOIN_VIEWL_FLAGS, have, 2) || !(have[0] | have[1])) {
            continue;
        }
        uint32_t lo = 0, hi = s->nviewl;
        while (lo < hi) {
            uint32_t mid = lo + (hi - lo) / 2u;
            if (s->viewl[mid].portable < mine->ids[i].portable) {
                lo = mid + 1u;
            } else {
                hi = mid;
            }
        }
        if (lo < s->nviewl && s->viewl[lo].portable == mine->ids[i].portable) {
            continue; /* the first pass */
        }
        const unsigned char none[2] = {0, 0};
        join_viewl_apply(object, vt, none, time);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- GRAVD's shape check ---- */

/* By (ship, view) each once, view 0 or 1, known flags, a parent exactly without NONE or UNMAPPED. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/shapes_census.rs */
static int join_gravd_shape(const join_gravd_rec *g, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        const join_gravd_rec *r = &g[i];
        if (!r->portable || r->rel > 1u || (r->flags & ~3u) || (r->flags == 3u) || !r->parent != !!r->flags ||
            (i && join_gravd_cmp(&g[i - 1], r) >= 0)) {
            return 0;
        }
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
