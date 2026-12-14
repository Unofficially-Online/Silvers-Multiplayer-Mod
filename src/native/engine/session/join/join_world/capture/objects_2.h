/* Join world part: SMOV and OMGS: wreck parts' static movement controllers, the steering ships'
 * omega-switched controllers. Included by session/join/join_world.h only. */

/* ---- SMOV: the static movement controllers of wreck parts ---- */

/* The session's drifting wreck engine held a static movement controller, which the save does not write: the
 * joiner's load left the engine without one. Laser towers built during the session are the same. The capture
 * takes every engine with a static controller and every part under a decelerating parent, with the
 * controller's transform. The admission writes the transform into the joiner's static controller; where the
 * object has none, it builds one as X4 does (allocator and constructor pinned) and hands it to the object's
 * own setter. Counted in the JOIN status row (smov=, with the reason of a refusal). */
#define JOIN_SMOV_CTL 0x200u
#define JOIN_SMOV_XF 0x10u
#define JOIN_SMOV_STATIC_VT 0x2a34b38u /* U::StaticMovementController */
#define JOIN_SMOV_LINDEC_VT 0x2c3f5f0u /* U::LinearDecelerationController */
#define JOIN_SMOV_ALLOC 0x14b7140u
#define JOIN_SMOV_CTOR 0x6bb2d0u
#define JOIN_SMOV_VBTABLE 0x2a34cf8u
#define JOIN_SMOV_VBOFF 0x2a34cfcu /* the vbtable's +4: the virtual base's offset (0x48) */
#define JOIN_SMOV_VB0 0x2a34938u
#define JOIN_SMOV_VT0 0x2a34970u
#define JOIN_SMOV_VB1 0x2a34b00u
#define JOIN_SMOV_VB2 0x2a34cc8u
#define JOIN_SMOV_SETTER 0x19e8u
typedef void *(*join_smov_alloc_fn)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned);
typedef void (*join_smov_set_fn)(void *, void *, char, void *);
static struct {
    join_smov_alloc_fn alloc;
    int pinned;
} join_smov_fn; /* tests */
static uint64_t join_smov_created, join_smov_written, join_smov_equal, join_smov_other, join_smov_missing;
static const char *join_smov_why = "-";
static char join_smov_why_text[48];
/* while the game runs, the setter refuses a part with this byte set */
#define JOIN_SMOV_PART_FLAG 0xd0u
/* the byte that turns the setter's checks on; 0 while a save loads */
#define JOIN_SMOV_RUNNING 0x2f4b9bcu
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/static_movement.rs */
static int join_smov_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_smov_rec *)a)->portable, y = ((const join_smov_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static int join_smov_kind(const unsigned char *o, uint32_t rva) { /* o's controller is of the vtable rva */
    unsigned char *c = NULL;
    uintptr_t vt = 0;
    return o && join_read(o + JOIN_SMOV_CTL, &c, 8) && c && join_read(c, &vt, 8) && vt == (uintptr_t)X4P(rva);
}
static void join_capture_smov(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        if (!t->ids[i].portable) {
            continue;
        }
        unsigned char *o = join_object(t->ids[i].runtime), *parent = NULL, *c = NULL;
        join_smov_rec r;
        uintptr_t vt = 0;
        if (!join_smov_kind(o, JOIN_SMOV_STATIC_VT) || !join_read(o + JOIN_SMOV_CTL, &c, 8) ||
            !join_read(o, &vt, 8)) {
            continue;
        }
        /* Every engine with a static controller, and every part under a decelerating wreck. */
        if (vt != (uintptr_t)X4P(JOIN_ENGR_VTABLE) &&
            (!join_read(o + JOIN_PARENT, &parent, 8) || !join_smov_kind(parent, JOIN_SMOV_LINDEC_VT))) {
            continue;
        }
        memset(&r, 0, sizeof(r));
        r.portable = t->ids[i].portable;
        if (!join_read(c + JOIN_SMOV_XF, r.xf, sizeof(r.xf))) {
            continue;
        }
        if (!JOIN_PUSH(t->smov, t->nsmov, cap, r)) {
            return;
        }
    }
    if (t->nsmov > 1) {
        qsort(t->smov, t->nsmov, sizeof(*t->smov), join_smov_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nsmov; i++) {
            if (k && t->smov[k - 1].portable == t->smov[i].portable) {
                continue;
            }
            t->smov[k++] = t->smov[i];
        }
        t->nsmov = k;
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
static int join_smov_pins(void) {
    static int done, ok;
    if (join_smov_fn.pinned) {
        return 1; /* a test's own allocator */
    }
    if (!done) {
        done = 1;
        int32_t off = 0;
        ok = hash_ok(X4P(JOIN_SMOV_ALLOC), 0x40,
                     "c4f2b09fc3f68e4e1d7c8b4e8abe7bfea677b0331eb1a26fb413a91abe45283d") &&
             hash_ok(X4P(JOIN_SMOV_CTOR), 0x5f,
                     "b1e05839626003a52edc51651cbccd4810d41757f4f5114346dd53c381a4b113") &&
             join_read(X4P(JOIN_SMOV_VBOFF), &off, 4) && off == 0x48;
        if (ok) {
            join_smov_fn.alloc = (join_smov_alloc_fn)(void *)(X4P(JOIN_SMOV_ALLOC));
        }
    }
    return ok;
}
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/static_movement.rs */
/* A static movement controller holding xf, built as X4's constructor builds it; NULL: no memory. */
static unsigned char *join_smov_make(const unsigned char *xf) {
    unsigned char *p = join_smov_fn.alloc ? (unsigned char *)join_smov_fn.alloc(0x60, 0, 0, 0, 0x10) : NULL;
    uintptr_t v;
    if (!p) {
        return NULL;
    }
    memset(p, 0, 0x60);
    v = (uintptr_t)X4P(JOIN_SMOV_VBTABLE);
    memcpy(p + 8, &v, 8);
    v = (uintptr_t)X4P(JOIN_SMOV_VB0);
    memcpy(p + 0x50, &v, 8);
    v = (uintptr_t)X4P(JOIN_SMOV_VT0);
    memcpy(p, &v, 8);
    v = (uintptr_t)X4P(JOIN_SMOV_VB1);
    memcpy(p + 0x50, &v, 8);
    v = (uintptr_t)X4P(JOIN_SMOV_STATIC_VT);
    memcpy(p, &v, 8);
    v = (uintptr_t)X4P(JOIN_SMOV_VB2);
    memcpy(p + 0x50, &v, 8);
    memcpy(p + JOIN_SMOV_XF, xf, 64);
    return p;
}
static void join_admit_smov(const join_tables *s, const join_tables *mine) {
    join_smov_created = join_smov_written = join_smov_equal = join_smov_other = join_smov_missing = 0;
    join_smov_why = "-";
    for (uint32_t i = 0; i < s->nsmov; i++) {
        const join_smov_rec *r = &s->smov[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable)), *c = NULL;
        if (!o || !join_read(o + JOIN_SMOV_CTL, &c, 8)) {
            ++join_smov_missing;
            continue;
        }
        if (c) {
            if (!join_smov_kind(o, JOIN_SMOV_STATIC_VT)) {
                ++join_smov_other;
                continue;
            } /* another kind: not ours to replace */
            if (join_poke((uintptr_t)(c + JOIN_SMOV_XF), r->xf, 64)) {
                ++join_smov_written;
            } else {
                ++join_smov_equal;
            }
            continue;
        }
        if (!join_smov_pins()) {
            join_smov_why = "pins";
            ++join_smov_other;
            continue;
        }
        uintptr_t vt = 0;
        join_smov_set_fn set = NULL;
        if (!join_read(o, &vt, 8) || !vt || !join_read((void *)(vt + JOIN_SMOV_SETTER), &set, 8) || !set) {
            join_smov_why = "setter";
            ++join_smov_other;
            continue;
        }
        /* X4's setter destroys a static controller at the identity: x goes in nudged, the transform after. */
        unsigned char xf[64];
        float x;
        memcpy(xf, r->xf, 64);
        memcpy(&x, xf, 4);
        if (x == 0.0f) {
            const float nudge = 1e-20f;
            memcpy(xf, &nudge, 4);
        }
        unsigned char *made = join_smov_make(xf);
        if (!made) {
            join_smov_why = "memory";
            ++join_smov_other;
            continue;
        }
        /* While the game runs the setter refuses a part whose flag byte is set, as a load's installs never
         * are: the byte goes to 0 around the call and back right after. */
        unsigned char flag = 0, running = 0, zero = 0;
        join_read(o + JOIN_SMOV_PART_FLAG, &flag, 1);
        join_read(X4P(JOIN_SMOV_RUNNING), &running, 1);
        if (flag) {
            join_poke((uintptr_t)(o + JOIN_SMOV_PART_FLAG), &zero, 1);
        }
        set(o, made, 1, NULL);
        if (flag) {
            join_poke((uintptr_t)(o + JOIN_SMOV_PART_FLAG), &flag, 1);
        }
        unsigned char *now = NULL;
        if (join_read(o + JOIN_SMOV_CTL, &now, 8) && now == made) {
            join_poke((uintptr_t)(made + JOIN_SMOV_XF), r->xf, 64);
            ++join_smov_created;
        } else {
            snprintf(join_smov_why_text, sizeof(join_smov_why_text), "not_set:d0=%02x:run=%02x", flag,
                     running);
            join_smov_why = join_smov_why_text;
            ++join_smov_other;
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- OMGS: the steering ships' omega-switched controllers ---- */

/* A lead pursuit reads a vector from the Agent's OmegaSwitched controller, which recomputes each axis lazily
 * from its history; a joiner's axis that had not run since its reset returned another vector. The object
 * holds no pointers but one std::vector per axis sub-object. The capture takes it raw for every Agent whose
 * flight model is the steering one, the never-written padding masked. With native_gate_join_omgs (a join
 * default) the admission writes it where it differs. A vector is never written raw: an empty session vector
 * empties the joiner's, a non-empty one is left. Counted in the JOIN status row (omgs=, omgs_vec=). */
#define JOIN_OMGS_VTABLE 0x2a24338u /* JPM::OmegaSwitched<JPVec3,double,MapCTC,3,20> */
#define JOIN_OMGS_HOLDER 0xf80u /* the Agent's motion block */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/omega_switched.rs */
static const uint32_t join_omgs_at[2] = {0xa0c8u, 0x16398u};
#endif /* X4MP_RUST_JOIN_WORLD */
typedef struct {
    uint16_t at, len;
} join_omgs_mask_t;
static join_omgs_mask_t join_omgs_mask[64];
static unsigned join_omgs_nmask;
#define JOIN_OMGS_VECTORS 6u /* 3 axes x 2 sub-objects */
#define JOIN_OMGS_VECTOR_AT 0x168u /* in the sub-object: begin, end, capacity */
static uint16_t join_omgs_vec[JOIN_OMGS_VECTORS]; /* object offsets of the vectors' begin */
static uint64_t join_omgs_vec_cleared, join_omgs_vec_equal, join_omgs_vec_kept, join_omgs_vec_differs;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/omega_switched.rs */
static void join_omgs_masks(void) {
    if (join_omgs_nmask) {
        return;
    }
    static const uint16_t data_pad[][2] = {
            {0x4c, 4}, {0xf22, 6}, {0xf8a, 6}, {0x1014, 4}, {0x1045, 3}}; /* object offsets */
    for (unsigned k = 0; k < sizeof(data_pad) / sizeof(*data_pad); k++) {
        join_omgs_mask[join_omgs_nmask++] = (join_omgs_mask_t){data_pad[k][0], data_pad[k][1]};
    }
    static const uint16_t sub_pad[][2] = {
            {0x130, 16}, {0x164, 4}, {0x194, 4}, {0x1a1, 7}, {0x1ac, 4}}; /* in each 0x1b0-byte sub-object */
    for (unsigned axis = 0; axis < 3u; axis++) {
        for (unsigned s = 0; s < 2u; s++) {
            const unsigned base = 0x50u + axis * 0x4f0u + (s ? 0x340u : 0x190u);
            for (unsigned k = 0; k < sizeof(sub_pad) / sizeof(*sub_pad); k++) {
                join_omgs_mask[join_omgs_nmask++] =
                        (join_omgs_mask_t){(uint16_t)(base + sub_pad[k][0]), sub_pad[k][1]};
            }
            join_omgs_vec[axis * 2u + s] = (uint16_t)(base + JOIN_OMGS_VECTOR_AT);
        }
    }
}
/* Does [at, at+n) touch a vector triple (never written raw)? */
static int join_omgs_in_vector(unsigned at, unsigned n) {
    for (unsigned v = 0; v < JOIN_OMGS_VECTORS; v++) {
        if (at < join_omgs_vec[v] + 24u && join_omgs_vec[v] < at + n) {
            return 1;
        }
    }
    return 0;
}
/* The joiner's own vector against the session's size, from the record's triple of the saver's pointers. */
static int join_omgs_vector(unsigned char *o, const join_omgs_rec *r, unsigned v) {
    uint64_t s[3], j[3];
    const unsigned at = join_omgs_vec[v];
    memcpy(s, r->data + (at - JOIN_OMGS_FROM), 24);
    if (!join_read(o + at, j, 24)) {
        return 0;
    }
    const int s_ok = s[0] <= s[1] && s[1] <= s[2] && !((s[1] - s[0]) % 8u),
              j_ok = j[0] <= j[1] && j[1] <= j[2] && !((j[1] - j[0]) % 8u);
    if (!s_ok || !j_ok) {
        ++join_omgs_vec_differs;
        return 0;
    }
    const uint64_t ns = (s[1] - s[0]) / 8u, nj = (j[1] - j[0]) / 8u;
    if (ns) {
        if (ns == nj) {
            ++join_omgs_vec_kept;
        } else {
            ++join_omgs_vec_differs;
        }
        return 0;
    }
    if (!nj) {
        ++join_omgs_vec_equal;
        return 0;
    }
    /* end = begin: empty, the joiner's own storage kept */
    const int changed = join_poke((uintptr_t)(o + at + 8u), &j[0], 8);
    ++join_omgs_vec_cleared;
    return changed;
}
static unsigned char *join_omgs_object(const unsigned char *agent, unsigned which) {
    unsigned char *holder = NULL, *o = NULL;
    uintptr_t vt = 0;
    if (!agent || which > 1u || !join_read(agent + JOIN_OMGS_HOLDER, &holder, 8) || !holder ||
        !join_read(holder + join_omgs_at[which], &o, 8) || !o || !join_read(o, &vt, 8) ||
        vt != (uintptr_t)X4P(JOIN_OMGS_VTABLE)) {
        return NULL;
    }
    return o;
}
#endif /* X4MP_RUST_JOIN_WORLD */
static int join_omgs_on;
static uint64_t join_omgs_written, join_omgs_equal, join_omgs_missing;
static uint32_t join_omgs_cap; /* the FLIGHT walk's OMGS capacity (reset with each new table) */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/omega_switched.rs */
static int join_capture_omgs(join_tables *t, const unsigned char *agent, uint64_t portable, uint32_t *cap) {
    join_omgs_masks();
    if (!t->omgs) {
        *cap = 0;
    }
    for (unsigned which = 0; which < 2u; which++) {
        unsigned char *o = join_omgs_object(agent, which);
        join_omgs_rec r;
        if (!o) {
            continue;
        }
        memset(&r, 0, sizeof(r));
        r.portable = portable;
        r.which = which;
        if (!join_read(o + JOIN_OMGS_FROM, r.data, JOIN_OMGS_BYTES)) {
            continue;
        }
        for (unsigned k = 0; k < join_omgs_nmask; k++) {
            memset(r.data + join_omgs_mask[k].at - JOIN_OMGS_FROM, 0, join_omgs_mask[k].len);
        }
        if (!JOIN_PUSH(t->omgs, t->nomgs, *cap, r)) {
            return join_note("memory");
        }
    }
    return 1;
}
static int join_omgs_cmp(const void *a, const void *b) {
    const join_omgs_rec *x = a, *y = b;
    return x->portable < y->portable   ? -1
           : x->portable > y->portable ? 1
           : x->which < y->which       ? -1
                                       : x->which > y->which;
}
static void join_sort_omgs(join_tables *t) {
    if (t->nomgs > 1) {
        qsort(t->omgs, t->nomgs, sizeof(*t->omgs), join_omgs_cmp);
    }
    uint32_t k = 0;
    for (uint32_t i = 0; i < t->nomgs; i++) {
        if (k && t->omgs[k - 1].portable == t->omgs[i].portable && t->omgs[k - 1].which == t->omgs[i].which) {
            continue;
        }
        if (k != i) {
            t->omgs[k] = t->omgs[i];
        }
        ++k;
    }
    t->nomgs = k;
}
/* The record's bytes between the masked ranges and the vector triples, each run only where it differs, then
 * each vector by its size. -1: the layout is not the one read. */
static int join_omgs_write(unsigned char *o, const join_omgs_rec *r) {
    int changed = 0;
    unsigned at = JOIN_OMGS_FROM;
    for (;;) {
        unsigned next = JOIN_OMGS_SIZE, len = 0;
        for (unsigned k = 0; k < join_omgs_nmask; k++) {
            if (join_omgs_mask[k].at >= at && join_omgs_mask[k].at < next) {
                next = join_omgs_mask[k].at;
                len = join_omgs_mask[k].len;
            }
        }
        for (unsigned v = 0; v < JOIN_OMGS_VECTORS; v++) {
            if (join_omgs_vec[v] >= at && join_omgs_vec[v] < next) {
                next = join_omgs_vec[v];
                len = 24u;
            }
        }
        if (next > at) {
            if (join_omgs_in_vector(at, next - at)) {
                return -1; /* a run across a vector: the layout is not the one read */
            }
            changed |= join_poke((uintptr_t)(o + at), r->data + (at - JOIN_OMGS_FROM), next - at);
        }
        if (next >= JOIN_OMGS_SIZE) {
            break;
        }
        at = next + len;
    }
    for (unsigned v = 0; v < JOIN_OMGS_VECTORS; v++) {
        changed |= join_omgs_vector(o, r, v);
    }
    return changed;
}
static void join_admit_omgs(const join_tables *s, const join_tables *mine) {
    join_omgs_written = join_omgs_equal = join_omgs_missing = 0;
    join_omgs_vec_cleared = join_omgs_vec_equal = join_omgs_vec_kept = join_omgs_vec_differs = 0;
    if (!join_omgs_on) {
        return;
    }
    join_omgs_masks();
    for (uint32_t i = 0; i < s->nomgs; i++) {
        const join_omgs_rec *r = &s->omgs[i];
        unsigned char *object = join_object(join_runtime_of(mine, r->portable));
        unsigned char *o = join_omgs_object(object ? join_nav_agent(object) : NULL, r->which);
        if (!o) {
            ++join_omgs_missing;
            continue;
        }
        const int w = join_omgs_write(o, r);
        if (w < 0) {
            ++join_omgs_missing;
            continue;
        }
        if (w) {
            ++join_omgs_written;
        } else {
            ++join_omgs_equal;
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
