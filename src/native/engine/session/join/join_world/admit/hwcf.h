/* Join world part: the joiner's ID lookup, HWCF (highway junctions) and the sampled admission rows.
 * Included by session/join/join_world.h only. */

/* ---- The joiner's ID lookup ---- */

#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/highways_navigation.rs */
static int join_id_portable_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_id_rec *)a)->portable, y = ((const join_id_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
/* The joiner's runtime ID of a portable ID (its IDS table, sorted by portable ID); 0: none. */
static uint64_t join_runtime_of(const join_tables *mine, uint64_t portable) {
    uint32_t lo = 0, hi = mine->nids;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        uint64_t p = mine->ids[mid].portable;
        if (p == portable) {
#ifdef JW_PLANT_HNRUNTIME
            return 0;
#endif
            return mine->ids[mid].runtime;
        }
        if (p < portable) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- HWCF: highway access points (version 13) ---- */

/* A highway's access points are a vector of Junctions built once at its set-up and never refreshed, so a load
 * holds other lists than the session's boot built. The saver writes every highway's fractions in list order;
 * a highway with none is one record of count 0. The joiner rewrites each list before the runtime ID skip: a
 * Junction takes a UniverseID, and until the skip the joiner's allocations come from its load list
 * (session/join/join_ids.h). Extra Junctions go through their destructor, missing ones through X4's
 * constructor or insert (all pinned). Every Junction's vtable and highway are checked before a write.
 * Switch: native_gate_join_hwcf (a join default).
 * Status: hwcf=on:highways:equal:rewritten:built:destroyed:missing:why hwcf_cap=records:unread. */
#define JOIN_HIGHWAY_VTABLE 0x2b091e0u /* U::Highway */
#define JOIN_HWCF_LIST 0x650u /* U::Highway: the Junction vector {begin, end, cap} */
#define JOIN_HWCF_JUNCTION_VT 0x2b181b0u /* U::Junction */
#define JOIN_HWCF_STRIDE 0x20u
#define JOIN_HWCF_CTOR 0x5bfff0u /* Junction(this, float fraction, Highway *) */
/* vector<Junction>::emplace(vector, at, const float *, Highway *const *) */
#define JOIN_HWCF_INSERT 0x678360u
#define JOIN_HWCF_DTOR 0x5c0060u /* Junction slot 0 (this, flags) */
typedef void *(*join_hwcf_ctor_fn)(void *self, float fraction, void *highway);
typedef void *(*join_hwcf_insert_fn)(void *vector, void *at, const float *fraction, void *const *highway);
typedef void *(*join_hwcf_dtor_fn)(void *self, unsigned flags);
static int join_hwcf_on; /* the switch: Lua setter at arming */
/* The admission's counters and its why text (main thread). */
static uint64_t join_hwcf_highways, join_hwcf_equal, join_hwcf_rewritten, join_hwcf_built,
        join_hwcf_destroyed, join_hwcf_missing;
static uint32_t join_hwcf_unread; /* the saver's capture: highways whose list is not carried */
static const char *join_hwcf_why = "-";
/* X4's Junction functions, set by the pins at the first admission or by a test (pinned = 1). */
static struct {
    join_hwcf_ctor_fn ctor;
    join_hwcf_insert_fn insert;
    join_hwcf_dtor_fn dtor;
    int pinned;
} join_hwcf_fn; /* tests */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/highways_navigation.rs */
static int join_hwcf_cmp(const void *a, const void *b) {
    const join_hwcf_rec *x = a, *y = b;
    return x->portable != y->portable ? (x->portable < y->portable ? -1 : 1)
           : x->index != y->index     ? (x->index < y->index ? -1 : 1)
                                      : 0;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* The package's shape: by highway, each once, count records (at most JOIN_HWCF_MAX) indexed from 0 with the
 * same count; a highway with none is one record. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/shapes_census.rs */
static int join_hwcf_shape(const join_hwcf_rec *r, uint32_t n) {
    for (uint32_t i = 0; i < n;) {
        const uint32_t span = r[i].count ? r[i].count : 1u;
        if (!r[i].portable || r[i].count > JOIN_HWCF_MAX || span > n - i ||
            (i && r[i - 1].portable >= r[i].portable)) {
            return 0;
        }
        for (uint32_t k = 0; k < span; k++) {
            if (r[i + k].portable != r[i].portable || r[i + k].index != k || r[i + k].count != r[i].count ||
                (!r[i].count && r[i + k].frac)) {
                return 0;
            }
        }
        i += span;
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/highways_navigation.rs */
/* A highway's list: its points' fractions in order, each a Junction of the image's vtable that names this
 * highway. 0: not so. */
static int join_hwcf_read(const unsigned char *highway, uint32_t frac[JOIN_HWCF_MAX], unsigned *n) {
    uintptr_t v[3] = {0, 0, 0};
    *n = 0;
    if (!join_read(highway + JOIN_HWCF_LIST, v, sizeof(v)) || (v[0] == 0) != (v[2] == 0) || v[1] < v[0] ||
        v[2] < v[1] || (v[1] - v[0]) % JOIN_HWCF_STRIDE || (v[1] - v[0]) / JOIN_HWCF_STRIDE > JOIN_HWCF_MAX) {
        return 0;
    }
    const unsigned m = (unsigned)((v[1] - v[0]) / JOIN_HWCF_STRIDE);
    for (unsigned i = 0; i < m; i++) {
        uintptr_t e[4] = {0, 0, 0, 0};
        if (!join_read((const unsigned char *)v[0] + (size_t)i * JOIN_HWCF_STRIDE, e, sizeof(e)) ||
            e[0] != (uintptr_t)X4P(JOIN_HWCF_JUNCTION_VT) || e[3] != (uintptr_t)highway) {
            return 0;
        }
        frac[i] = (uint32_t)e[2]; /* +0x10 the float; +0x14 is padding the constructor leaves */
#ifdef JW_PLANT_HNFRAC
        frac[i] ^= 1u;
#endif
    }
    *n = m;
    return 1;
}
static int join_hwcf_is_highway(const unsigned char *object) {
    uintptr_t vt = 0;
    return object && join_read(object, &vt, 8) && vt == (uintptr_t)X4P(JOIN_HIGHWAY_VTABLE);
}
/* The saver's HWCF: every highway's list, sorted by portable ID and index. */
static void join_capture_hwcf(join_tables *t) {
    uint32_t cap = 0, frac[JOIN_HWCF_MAX];
    join_hwcf_unread = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *object = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL;
        unsigned n = 0;
        if (!join_hwcf_is_highway(object)) {
            continue;
        }
        if (!join_hwcf_read(object, frac, &n)) {
            ++join_hwcf_unread;
            continue;
        }
        for (unsigned k = 0; k < (n ? n : 1u); k++) {
            join_hwcf_rec r;
            memset(&r, 0, sizeof(r));
            r.portable = t->ids[i].portable;
            r.index = (uint16_t)k;
            r.count = (uint16_t)n;
            r.frac = n ? frac[k] : 0u;
            if (!JOIN_PUSH(t->hwcf, t->nhwcf, cap, r)) {
                return;
            }
        }
    }
    if (t->nhwcf > 1) {
        qsort(t->hwcf, t->nhwcf, sizeof(*t->hwcf), join_hwcf_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* X4's Junction functions, checked once against their pins; a test's own functions count as pinned. */
static int join_hwcf_pins(void) {
    static int done, ok;
    if (join_hwcf_fn.pinned) {
        return 1; /* a test's own functions */
    }
    if (!done) {
        done = 1;
        ok = hash_ok(X4P(JOIN_HWCF_CTOR), 0x68,
                     "c297fdd4186b6f6da6571fac2d529f8d478f39b8bae6a44ca9cd6d01c3e9c77e") &&
             hash_ok(X4P(JOIN_HWCF_INSERT), 0x13c,
                     "5ef0191792803925e8113b3c5380d90af2a93db0b6df77bf23eb5d80113c476e") &&
             hash_ok(X4P(0x5f5200u), 0xac,
                     "dad430e0dc497a279c2e77bc122ff24e7844fdc6cc42989b123e2b8181767fb4") && /* the appender */
             hash_ok(X4P(0x5fb040u), 0x146,
                     "f4e1fa8001be9d6d7e940997d41a5b48e77f38b251034c12adf678704370051a") && /* the reader */
             hash_ok(X4P(JOIN_HWCF_DTOR), 0x77,
                     "ff95d4b9641a908659bdae36acaea544a11365df18d70ecf997ada715247d765") &&
             hash_ok(X4P(0x5c00e0u), 0x60,
                     "32a8f4ddb75c83768a005f593934de1e5abe5783f4aefbe6765df5a0869b2b86"); /* its body */
        if (ok) {
            join_hwcf_fn.ctor = (join_hwcf_ctor_fn)(void *)(X4P(JOIN_HWCF_CTOR));
            join_hwcf_fn.insert = (join_hwcf_insert_fn)(void *)(X4P(JOIN_HWCF_INSERT));
            join_hwcf_fn.dtor = (join_hwcf_dtor_fn)(void *)(X4P(JOIN_HWCF_DTOR));
        }
    }
    return ok;
}
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/highways_navigation.rs */
/* One highway's list to the session's fractions in want; n is the joiner's own count. */
static void join_hwcf_apply(unsigned char *highway, const join_hwcf_rec *want, unsigned count, unsigned n) {
    /* {begin, end, cap}: read and shaped by join_hwcf_read */
    uintptr_t *v = (uintptr_t *)(highway + JOIN_HWCF_LIST);
    const unsigned keep = n < count ? n : count;
    for (unsigned k = 0; k < keep; k++) {
        memcpy((unsigned char *)v[0] + (size_t)k * JOIN_HWCF_STRIDE + 0x10u, &want[k].frac, 4);
    }
    for (unsigned k = count; k < n; k++) {
        join_hwcf_fn.dtor((unsigned char *)v[0] + (size_t)k * JOIN_HWCF_STRIDE, 0);
        ++join_hwcf_destroyed;
    }
    if (n > count) {
        v[1] = v[0] + (uintptr_t)count * JOIN_HWCF_STRIDE;
    }
    for (unsigned k = n; k < count; k++) {
        float f;
        memcpy(&f, &want[k].frac, 4);
        void *self = highway;
        if (v[1] == v[2]) {
            join_hwcf_fn.insert(v, (void *)v[1], &f, &self); /* moves the list and sets the vector */
        } else {
            join_hwcf_fn.ctor((void *)v[1], f, highway);
            v[1] += JOIN_HWCF_STRIDE;
        }
        ++join_hwcf_built;
#ifdef JW_PLANT_HNBUILD
        ++join_hwcf_built;
#endif
    }
}
/* HWCF on the joiner: every highway's list as the session's, before the runtime ID skip. */
static void join_admit_hwcf(const join_tables *s) {
    join_hwcf_highways = join_hwcf_equal = join_hwcf_rewritten = join_hwcf_built = join_hwcf_destroyed =
            join_hwcf_missing = 0;
    join_hwcf_why = "-";
    if (!join_hwcf_on || s->version < 13) {
        join_hwcf_why = "off";
        return;
    }
    if (!s->nhwcf) {
        join_hwcf_why = "none";
        return;
    }
    if (!join_hwcf_pins()) {
        join_hwcf_why = "pins";
        return;
    }
    join_tables mine;
    memset(&mine, 0, sizeof(mine));
    if (!join_world_ids(&mine)) {
        join_tables_free(&mine);
        join_hwcf_why = "ids";
        return;
    }
    if (mine.nids > 1) {
        qsort(mine.ids, mine.nids, sizeof(*mine.ids), join_id_portable_cmp);
    }
    uint32_t have[JOIN_HWCF_MAX];
    /* the package's shape: by highway, count records each (one for none) */
    for (uint32_t i = 0; i < s->nhwcf;) {
        const join_hwcf_rec *r = &s->hwcf[i];
        const unsigned count = r->count, span = count ? count : 1u;
        unsigned n = 0;
        unsigned char *highway = join_object(join_runtime_of(&mine, r->portable));
        ++join_hwcf_highways;
        i += span;
        if (!join_hwcf_is_highway(highway) || !join_hwcf_read(highway, have, &n)) {
            ++join_hwcf_missing;
            continue;
        }
        int same = n == count;
        for (unsigned k = 0; same && k < count; k++) {
            same = have[k] == r[k].frac;
        }
        if (same) {
            ++join_hwcf_equal;
            continue;
        }
        join_hwcf_apply(highway, r, count, n);
        ++join_hwcf_rewritten;
#ifdef JW_PLANT_HNREWRITE
        ++join_hwcf_rewritten;
#endif
    }
    join_tables_free(&mine);
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- The admission's sampled rows ---- */

/* One sampled row of the admission: at most JOIN_WORLD_ROWS per kind (counted in *rows), JOIN_ROWS in all. */
static void join_world_row(unsigned *rows, const char *format, ...) {
    if (*rows >= JOIN_WORLD_ROWS || join_rx.nrows >= JOIN_ROWS) {
        return;
    }
    ++*rows;
    va_list list;
    va_start(list, format);
    vsnprintf(join_rx.rows[join_rx.nrows], sizeof(join_rx.rows[0]), format, list);
    va_end(list);
    ++join_rx.nrows;
}
