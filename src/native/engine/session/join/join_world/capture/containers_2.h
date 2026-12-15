#ifndef X4MP_RUST_JOIN_WORLD
/* Join world part: DKEY, DRON, REFP, SPWN and BNDS: dock door keys, drone modes, price hundredths, spawn
 * origins, station bounds. Included by session/join/join_world.h only. */

/* ---- DKEY: the keys of the dock doors' map ---- */

/* The doors' map is a tree keyed by a door's component. A load's set-up puts in an entry for the container
 * itself, which a session's map holds only while that door is open or closing. Where the session's map is not
 * empty DOOR leaves the joiner's, so the joiner kept an entry the session did not have and its doors closed
 * on the joiner alone. The saver records every key of every container whose map is not empty. With
 * native_gate_join_door the joiner removes each of its entries whose key the session's map lacks, through the
 * engine's own removal. A container with a key either side cannot name is left. Counted in the JOIN status
 * row (dkey=). */
#define JOIN_DKEY_REMOVE 0x42de30u
#define JOIN_DKEY_MAX 64u
/* in Rust: session/join/join_world/state.rs */
static uint64_t join_dkey_removed, join_dkey_equal, join_dkey_lacking, join_dkey_missing;
static void join_dkey_remove_native(unsigned char *container, uint64_t key) {
    unsigned char fake[16];
    memset(fake, 0, sizeof(fake));
    memcpy(fake + 8, &key, 8);
    ((void (*)(void *, void *))(void *)(X4P(JOIN_DKEY_REMOVE)))(container, fake);
}
/* in Rust: session/join/join_world/state.rs */
static void (*join_dkey_remove)(unsigned char *, uint64_t) = join_dkey_remove_native; /* tests replace it */
/* The keys (runtime IDs) of a container's door map in order: their count, -1 when the tree does not read as
 * one. */
static int join_dkey_keys(const unsigned char *o, uint64_t *keys, unsigned cap) {
    unsigned char *stack[64], *node = NULL;
    unsigned depth = 0, n = 0, visits = 0;
    if (!join_read(o + JOIN_DOOR_MAP + 8u, &node, 8)) {
        return -1;
    }
    while (node || depth) { /* in order: the left subtree, the node, the right subtree */
        if (++visits > 4u * JOIN_DKEY_MAX) {
            return -1;
        }
        if (node) {
            if (depth >= 64u) {
                return -1;
            }
            stack[depth++] = node;
            if (!join_read(node + 8, &node, 8)) {
                return -1;
            }
            continue;
        }
        node = stack[--depth];
        uint64_t key = 0;
        if (!join_read(node + 0x20, &key, 8) || n >= cap) {
            return -1;
        }
        keys[n++] = key;
        if (!join_read(node + 0x10, &node, 8)) {
            return -1;
        }
    }
    return (int)n;
}
static int join_dkey_cmp(const void *a, const void *b) {
    const join_dkey_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    return x->key < y->key ? -1 : x->key > y->key;
}
static void join_capture_dkey(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL;
        uint32_t kind;
        uint64_t root = 0, keys[JOIN_DKEY_MAX];
        int n;
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_DOOR_MAP + 8u, &root, 8) || !root ||
            (n = join_dkey_keys(o, keys, JOIN_DKEY_MAX)) <= 0) {
            continue;
        }
        for (int k = 0; k < n; k++) {
            unsigned klass;
            join_dkey_rec r;
            r.portable = t->ids[i].portable;
            r.key = keys[k] ? join_key(keys[k], &klass) : 0;
#ifdef JW_PLANT_DKEYKEY
            r.key ^= 1u;
#endif
            if (!JOIN_PUSH(t->dkey, t->ndkey, cap, r)) {
                return;
            }
        }
    }
    if (t->ndkey > 1) {
        qsort(t->dkey, t->ndkey, sizeof(*t->dkey), join_dkey_cmp);
    }
    uint32_t n = 0; /* each (container, key) once */
    for (uint32_t i = 0; i < t->ndkey; i++) {
        if (!n || join_dkey_cmp(&t->dkey[n - 1], &t->dkey[i])) {
            t->dkey[n++] = t->dkey[i];
        }
    }
    t->ndkey = n;
}
static void join_admit_dkey(const join_tables *s, const join_tables *mine) {
    join_dkey_removed = join_dkey_equal = join_dkey_lacking = join_dkey_missing = 0;
    if (!join_door_on) {
        return;
    }
    for (uint32_t i = 0, j; i < s->ndkey; i = j) {
        /* the container's keys [i, j), the unnamed (0) first */
        for (j = i; j < s->ndkey && s->dkey[j].portable == s->dkey[i].portable; j++) {
        }
        unsigned char *o = join_object(join_runtime_of(mine, s->dkey[i].portable));
        uint32_t kind;
        uint64_t keys[JOIN_DKEY_MAX], drop[JOIN_DKEY_MAX];
        int n;
        if (!s->dkey[i].key || !join_need_is(o, &kind) || (n = join_dkey_keys(o, keys, JOIN_DKEY_MAX)) < 0) {
            ++join_dkey_missing;
            continue;
        }
        unsigned found = 0, ndrop = 0;
        int unnamed = 0;
        for (int k = 0; k < n; k++) {
            unsigned klass;
            const uint64_t p = keys[k] ? join_key(keys[k], &klass) : 0;
            int in = 0;
            if (!p) {
                unnamed = 1;
                break;
            }
            for (uint32_t q = i; q < j && !in; q++) {
                in = s->dkey[q].key == p;
            }
            if (in) {
                ++found;
            } else {
                drop[ndrop++] = keys[k];
            }
        }
        if (unnamed) {
            ++join_dkey_missing;
            continue;
        }
        for (unsigned k = 0; k < ndrop; k++) {
            join_dkey_remove(o, drop[k]); /* after the walk: a removal rebalances the tree */
        }
#ifdef JW_PLANT_DKEYLACK
        ++found;
#endif
        if (found < j - i) {
            ++join_dkey_lacking;
        }
        if (ndrop) {
            ++join_dkey_removed;
        } else {
            ++join_dkey_equal;
        }
    }
}

/* ---- DRON: the pending and user drone modes ---- */

/* A Defensible keeps three drone modes, one pending mode for each and the user's transport mode. The save
 * writes the current modes again in the places of the pending ones and the user's, so after a load every
 * pending mode is the current one, and a docked miner's drones did other work on the joiner. The saver
 * records every container whose pending or user modes are not its current ones. With native_gate_join_dron (a
 * join default) the joiner writes them there. Counted in the JOIN status row (dron=). */
#define JOIN_DRON_MODES 0x688u
/* in Rust: session/join/join_world/state.rs */
static int join_dron_on;
static uint64_t join_dron_written, join_dron_equal, join_dron_missing;
static int join_dron_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_dron_rec *)a)->portable, y = ((const join_dron_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_dron(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL;
        uint32_t kind, w[7];
        join_dron_rec r;
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_DRON_MODES, w, sizeof(w))) {
            continue;
        }
        if (w[3] == w[0] && w[4] == w[1] && w[5] == w[2] && w[6] == w[2]) {
            continue; /* as a load leaves it */
        }
        if (w[3] >= 0x40u || w[4] >= 0x40u || w[5] >= 0x40u || w[6] >= 0x40u) {
            continue;
        }
        r.portable = t->ids[i].portable;
        memcpy(r.pending, w + 3, 12);
        r.user = w[6];
#ifdef JW_PLANT_DRONUSER
        r.user ^= 1u;
#endif
        if (!JOIN_PUSH(t->dron, t->ndron, cap, r)) {
            return;
        }
    }
    if (t->ndron > 1) {
        qsort(t->dron, t->ndron, sizeof(*t->dron), join_dron_cmp);
    }
    uint32_t n = 0; /* each container once */
    for (uint32_t i = 0; i < t->ndron; i++) {
        if (!n || t->dron[n - 1].portable != t->dron[i].portable) {
            t->dron[n++] = t->dron[i];
        }
    }
    t->ndron = n;
}
static void join_admit_dron(const join_tables *s, const join_tables *mine) {
    join_dron_written = join_dron_equal = join_dron_missing = 0;
    if (!join_dron_on) {
        return;
    }
    for (uint32_t i = 0; i < s->ndron; i++) {
        const join_dron_rec *r = &s->dron[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable));
        uint32_t kind, w[4], want[4];
        if (!join_need_is(o, &kind) || !join_read(o + JOIN_DRON_MODES + 12u, w, sizeof(w))) {
            ++join_dron_missing;
            continue;
        }
        memcpy(want, r->pending, 12);
        want[3] = r->user;
        if (!memcmp(w, want, sizeof(w))) {
            ++join_dron_equal;
            continue;
        }
#ifdef JW_PLANT_DRONWRITE
        want[0] ^= 1u;
#endif
        memcpy(o + JOIN_DRON_MODES + 12u, want, sizeof(want));
        ++join_dron_written;
    }
}

/* ---- REFP: the price lists' hundredths ---- */

/* A container keeps two price lists, override and reference, in hundredths of a credit. The save writes each
 * price in whole credits and the load reads it back, so a load drops the hundredths. The saver records every
 * entry with hundredths. With native_gate_join_refp (a join default) the joiner writes it where its entry
 * holds what a load of the save gives. Counted in the JOIN status row (refp=). */
#define JOIN_REFP_OVERRIDE 0x798u
#define JOIN_REFP_REFERENCE 0x808u
#define JOIN_REFP_MAX 1024u
/* in Rust: session/join/join_world/state.rs */
static int join_refp_on;
static uint64_t join_refp_written, join_refp_equal, join_refp_apart, join_refp_missing;
/* A container's price list: 1 with *base and *n, 0 unreadable. */
static int join_refp_list(unsigned char *o, uint32_t which, unsigned char **base, uint64_t *n) {
    unsigned char *v = o + (which ? JOIN_REFP_REFERENCE : JOIN_REFP_OVERRIDE);
    uint64_t cap = 0;
    *base = NULL;
    *n = 0;
    if (!join_read(v + 0x60, &cap, 8) || !join_read(v + 0x68, n, 8) || cap < 4u || *n > cap ||
        *n > JOIN_REFP_MAX) {
        return 0;
    }
    if (cap == 4u) {
        *base = v;
    } else if (!join_read(v, base, 8) || !*base) {
        return 0;
    }
    return 1;
}
static int join_refp_cmp(const void *a, const void *b) {
    const join_refp_rec *x = a, *y = b;
    if (x->portable != y->portable) {
        return x->portable < y->portable ? -1 : 1;
    }
    if (x->which != y->which) {
        return x->which < y->which ? -1 : 1;
    }
    return x->ware < y->ware ? -1 : x->ware > y->ware;
}
static void join_capture_refp(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL;
        uint32_t kind;
        if (!join_need_is(o, &kind)) {
            continue;
        }
        for (uint32_t which = 0; which < 2u; which++) {
            unsigned char *base;
            uint64_t n;
            if (!join_refp_list(o, which, &base, &n)) {
                continue;
            }
            for (uint64_t e = 0; e < n; e++) {
                unsigned char *w = NULL;
                join_refp_rec r;
                memset(&r, 0, sizeof(r));
                if (!join_read(base + 24u * e, &w, 8) || !join_read(base + 24u * e + 8u, &r.buy, 8) ||
                    !join_read(base + 24u * e + 16u, &r.sell, 8)) {
                    break;
                }
                if (!(r.buy % 100) && !(r.sell % 100)) {
                    continue; /* whole credits: the save keeps it */
                }
                r.portable = t->ids[i].portable;
                r.which = which;
                r.ware = join_need_ware(w);
#ifdef JW_PLANT_REFPBUY
                r.buy ^= 1;
#endif
                if (!r.ware) {
                    continue;
                }
                if (!JOIN_PUSH(t->refp, t->nrefp, cap, r)) {
                    return;
                }
            }
        }
    }
    if (t->nrefp > 1) {
        qsort(t->refp, t->nrefp, sizeof(*t->refp), join_refp_cmp);
    }
    uint32_t n = 0; /* each entry once */
    for (uint32_t i = 0; i < t->nrefp; i++) {
        if (!n || join_refp_cmp(&t->refp[n - 1], &t->refp[i])) {
            t->refp[n++] = t->refp[i];
        }
    }
    t->nrefp = n;
}
static void join_admit_refp(const join_tables *s, const join_tables *mine) {
    join_refp_written = join_refp_equal = join_refp_apart = join_refp_missing = 0;
    if (!join_refp_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nrefp; i++) {
        const join_refp_rec *r = &s->refp[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable)), *base, *at = NULL;
        uint32_t kind;
        uint64_t n;
        if (!join_need_is(o, &kind) || !join_refp_list(o, r->which, &base, &n)) {
            ++join_refp_missing;
            continue;
        }
        for (uint64_t e = 0; e < n && !at; e++) {
            unsigned char *w = NULL;
            if (join_read(base + 24u * e, &w, 8) && join_need_ware(w) == r->ware) {
                at = base + 24u * e;
            }
        }
        if (!at) {
            ++join_refp_missing;
            continue;
        }
        int64_t have[2];
        if (!join_read(at + 8, have, 16)) {
            ++join_refp_missing;
            continue;
        }
        if (have[0] == r->buy && have[1] == r->sell) {
            ++join_refp_equal;
            continue;
        }
        if (have[0] != r->buy / 100 * 100 || have[1] != r->sell / 100 * 100) {
            ++join_refp_apart;
            continue;
        } /* not what a load of it gives */
        memcpy(at + 8, &r->buy, 8);
#ifdef JW_PLANT_REFPSELL
        memcpy(at + 16, &r->buy, 8);
#else
        memcpy(at + 16, &r->sell, 8);
#endif
        ++join_refp_written;
    }
}

/* ---- SPWN: where a field-spawned object came from ---- */

/* An object spawned from a region's field keeps an origin record: its region, field, resource area and a
 * persistent flag. The save writes the region and the flag only, so after a load nothing comes off the
 * resource area when the object enters a space, and the yields parted. The saver records each such object's
 * field and area by index. With native_gate_join_spwn (a join default) the joiner writes them where its
 * record names the same region and holds neither. Counted in the JOIN status row (spwn=). */
#define JOIN_SPWN_ORIGIN 0x3e0u
#define JOIN_SPWN_VTABLE 0x2c4d4c8u
#define JOIN_SPWN_AREA_VTABLE 0x2b1d870u
#define JOIN_SPWN_AREA_SECTOR 0x38u
#define JOIN_SPWN_SECTOR_AREAS 0x3f8u
#define JOIN_SPWN_FIELD 1u
#define JOIN_SPWN_AREA 2u
#define JOIN_SPWN_MAX 4096u
/* in Rust: session/join/join_world/state.rs */
static uintptr_t join_spwn_vt, join_spwn_area_vt; /* tests: synthetic vtables (0: the image's classes) */
static int join_spwn_on;
static uint64_t join_spwn_written, join_spwn_equal, join_spwn_apart, join_spwn_missing;
/* A resource area by its runtime ID, looked up as OnWarpEvent does: join_object's lookup finds components
 * only, not areas. */
static unsigned char *join_spwn_lookup(uint64_t runtime) {
    void *map = join_world_map;
    join_find_fn find = join_world_find;
    if (!find) {
        find = (join_find_fn)(X4P(0xced70));
        map = NULL;
        if (!join_read(X4P(0x6cf1500), &map, 8)) {
            return NULL;
        }
    }
    if (!map || !runtime) {
        return NULL;
    }
    unsigned char *object = find(map, runtime, 0);
    uint64_t id = 0;
    return object && join_read(object + 8, &id, 8) && id == runtime ? object : NULL;
}
static int join_spwn_class(const unsigned char *p, uintptr_t test, uint32_t rva) {
    uintptr_t vt = 0;
    return p && join_read(p, &vt, 8) && vt == (test ? test : (uintptr_t)X4P(rva));
}
/* An object's region spawn source: 1 with the record and its region, field, area and persistent words. */
static int join_spwn_source(const unsigned char *o, unsigned char **src, uintptr_t v[4]) {
    *src = NULL;
    return o && join_read(o + JOIN_SPWN_ORIGIN, src, 8) &&
           join_spwn_class(*src, join_spwn_vt, JOIN_SPWN_VTABLE) && join_read(*src + 8, v, 32);
}
/* The index of p in the pointer vector [v[0], v[1]): UINT32_MAX when it is not there. */
static uint32_t join_spwn_index(const uintptr_t v[2], const void *p) {
    for (uintptr_t q = v[0]; q < v[1]; q += 8) {
        uintptr_t x = 0;
        if (join_read((void *)q, &x, 8) && x == (uintptr_t)p) {
            return (uint32_t)((q - v[0]) / 8u);
        }
    }
    return UINT32_MAX;
}
/* A sector's resource areas: 1 with the vector's ends. */
static int join_spwn_areas(const unsigned char *sector, uintptr_t a[2]) {
    a[0] = a[1] = 0;
    return sector && join_read(sector + JOIN_SPWN_SECTOR_AREAS, a, 16) && a[1] >= a[0] &&
           !((a[1] - a[0]) & 7u) && (a[1] - a[0]) / 8u <= 4096u;
}
static int join_spwn_cmp(const void *a, const void *b) {
    const join_spwn_rec *x = a, *y = b;
    return x->portable < y->portable ? -1 : x->portable > y->portable;
}
static void join_capture_spwn(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *o = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, *src, *area,
                      *sector = NULL;
        uintptr_t v[4], f[2], a[2];
        uint64_t rt = 0;
        unsigned klass;
        if (!join_spwn_source(o, &src, v) || (!v[1] && !v[2])) {
            continue;
        }
        join_spwn_rec r;
        memset(&r, 0, sizeof(r));
        r.portable = t->ids[i].portable;
        if (!join_fobj_fields((unsigned char *)v[0], f) || !join_read((unsigned char *)v[0] + 8, &rt, 8) ||
            !rt || !(r.region = join_key(rt, &klass))) {
            continue;
        }
        if (v[1]) {
            if ((r.field = join_spwn_index(f, (void *)v[1])) == UINT32_MAX) {
                continue;
            }
            r.flags |= JOIN_SPWN_FIELD;
#ifdef JW_PLANT_SPWNFIELD
            r.field ^= 1u;
#endif
        }
        if (v[2]) {
            area = join_spwn_lookup(v[2]);
            rt = 0;
            if (!join_spwn_class(area, join_spwn_area_vt, JOIN_SPWN_AREA_VTABLE) ||
                !join_read(area + JOIN_SPWN_AREA_SECTOR, &sector, 8) || !join_spwn_areas(sector, a) ||
                !join_read(sector + 8, &rt, 8) || !rt || !(r.sector = join_key(rt, &klass)) ||
                (r.area = join_spwn_index(a, area)) == UINT32_MAX) {
                continue;
            }
            r.flags |= JOIN_SPWN_AREA;
        }
        if (t->nspwn >= JOIN_SPWN_MAX || !JOIN_PUSH(t->spwn, t->nspwn, cap, r)) {
            return;
        }
    }
    if (t->nspwn > 1) {
        qsort(t->spwn, t->nspwn, sizeof(*t->spwn), join_spwn_cmp);
    }
    uint32_t n = 0; /* each object once */
    for (uint32_t i = 0; i < t->nspwn; i++) {
        if (!n || t->spwn[n - 1].portable != t->spwn[i].portable) {
            t->spwn[n++] = t->spwn[i];
        }
    }
    t->nspwn = n;
}
static void join_admit_spwn(const join_tables *s, const join_tables *mine) {
    join_spwn_written = join_spwn_equal = join_spwn_apart = join_spwn_missing = 0;
    if (!join_spwn_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nspwn; i++) {
        const join_spwn_rec *r = &s->spwn[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable)), *src,
                      *region = join_fobj_region(s, mine, r->region);
        uintptr_t v[4], f[2], a[2], want[2] = {0, 0};
        if (!join_spwn_source(o, &src, v) || (unsigned char *)v[0] != region ||
            !join_fobj_fields(region, f)) {
            ++join_spwn_missing;
            continue;
        }
        if (r->flags & JOIN_SPWN_FIELD &&
            ((uint64_t)r->field >= (f[1] - f[0]) / 8u ||
             !join_read((void *)(f[0] + 8u * r->field), &want[0], 8) || !want[0])) {
            ++join_spwn_missing;
            continue;
        }
        if (r->flags & JOIN_SPWN_AREA) {
            unsigned char *sector = join_fobj_region(s, mine, r->sector), *area = NULL;
            if (!join_spwn_areas(sector, a) || (uint64_t)r->area >= (a[1] - a[0]) / 8u ||
                !join_read((void *)(a[0] + 8u * r->area), &area, 8) ||
                !join_spwn_class(area, join_spwn_area_vt, JOIN_SPWN_AREA_VTABLE) ||
                !join_read(area + 8, &want[1], 8) || !want[1]) {
                ++join_spwn_missing;
                continue;
            }
        }
        if (v[1] == want[0] && v[2] == want[1]) {
            ++join_spwn_equal;
            continue;
        }
        if (v[1] || v[2]) {
            ++join_spwn_apart;
            continue;
        } /* not what a load leaves */
#ifdef JW_PLANT_SPWNAREA
        want[1] = 0;
#endif
        memcpy(src + 0x10, want, 16);
        ++join_spwn_written;
    }
}

/* ---- BNDS: the stations' bounding structs ---- */

/* in Rust: session/join/join_world/state.rs */
/* A station's size and an obstacle volume come from bounding structs the session grew module by module and
 * the joiner's load rebuilt in one pass, an ulp or more apart. The capture takes the five structs and the six
 * floats after them of every station. With native_gate_join_bnds (a join default) the admission writes the
 * session's where they differ. Counted in the JOIN status row (bnds=). */
static int join_bnds_on;
static uint64_t join_bnds_written, join_bnds_equal, join_bnds_missing;
#define JOIN_BNDS_GETTER 0x7eb460u /* the station's size getter, vtable +0x14b0 */
#define JOIN_BNDS_BYTES 0x24u /* centre, extents, radius */
#define JOIN_BNDS_TAIL 0xd50u /* six floats */
/* in Rust: x4 facts (port_tail_join.facts), read by c_api.rs bounds_offset */
static const unsigned join_bnds_at[JOIN_BNDS_STRUCTS] = {0xc90u, 0xcc0u, 0xcf0u, 0xc60u, 0xd20u};
static int join_bnds_type(unsigned char *o) {
    uintptr_t vt = 0, fn = 0;
    return o && join_read(o, &vt, 8) && vt && join_read((void *)(vt + 0x14b0u), &fn, 8) &&
           fn == (uintptr_t)X4P(JOIN_BNDS_GETTER);
}
static int join_bnds_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_bnds_rec *)a)->portable, y = ((const join_bnds_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static int join_bnds_read(unsigned char *o, uint32_t word[JOIN_BNDS_WORDS]) {
    for (unsigned k = 0; k < JOIN_BNDS_STRUCTS; k++) {
        if (!join_read(o + join_bnds_at[k], word + k * 9u, JOIN_BNDS_BYTES)) {
            return 0;
        }
    }
    return join_read(o + JOIN_BNDS_TAIL, word + JOIN_BNDS_STRUCTS * 9u, 4u * JOIN_BNDS_TAIL_WORDS);
}
static void join_capture_bnds(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        if (!t->ids[i].portable) {
            continue;
        }
        unsigned char *o = join_object(t->ids[i].runtime);
        join_bnds_rec r;
        if (!join_bnds_type(o)) {
            continue;
        }
        memset(&r, 0, sizeof(r));
        r.portable = t->ids[i].portable;
        if (!join_bnds_read(o, r.word)) {
            continue;
        }
#ifdef JW_PLANT_BNDSWORD
        r.word[0] ^= 1u;
#endif
        if (!JOIN_PUSH(t->bnds, t->nbnds, cap, r)) {
            return;
        }
    }
    if (t->nbnds > 1) {
        qsort(t->bnds, t->nbnds, sizeof(*t->bnds), join_bnds_cmp);
    }
    {
        uint32_t k = 0;
        for (uint32_t i = 0; i < t->nbnds; i++) {
            if (k && t->bnds[k - 1].portable == t->bnds[i].portable) {
                continue;
            }
            t->bnds[k++] = t->bnds[i];
        }
        t->nbnds = k;
    }
}
static void join_admit_bnds(const join_tables *s, const join_tables *mine) {
    join_bnds_written = join_bnds_equal = join_bnds_missing = 0;
    if (!join_bnds_on) {
        return;
    }
    for (uint32_t i = 0; i < s->nbnds; i++) {
        const join_bnds_rec *r = &s->bnds[i];
        unsigned char *o = join_object(join_runtime_of(mine, r->portable));
        if (!join_bnds_type(o)) {
            ++join_bnds_missing;
            continue;
        }
        int changed = 0;
        for (unsigned k = 0; k < JOIN_BNDS_STRUCTS; k++) {
            changed |= join_poke((uintptr_t)(o + join_bnds_at[k]), r->word + k * 9u, JOIN_BNDS_BYTES);
        }
        changed |= join_poke((uintptr_t)(o + JOIN_BNDS_TAIL), r->word + JOIN_BNDS_STRUCTS * 9u,
                             4u * JOIN_BNDS_TAIL_WORDS);
#ifdef JW_PLANT_BNDSCOUNT
        changed = !changed;
#endif
        if (changed) {
            ++join_bnds_written;
        } else {
            ++join_bnds_equal;
        }
    }
}
#endif
