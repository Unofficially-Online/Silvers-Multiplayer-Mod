/* Join world part: ANIT on the joiner and the JOIN_EVQT_DIFF rows. Included by session/join/join_world.h
 * only. */

/* ---- ANIT: pending animation ticks ---- */

/* Per keyed source, the joiner's pending animation ticks against the session's, by time. Where they differ
 * and every session tick has its listener record and a part in the state that listener waits for, the
 * joiner's ticks go with their fence and cockpit listeners, and each session tick is made as X4 makes it: a
 * listener registered on the source and an event posted at the session's time. Otherwise the source stays as
 * it is (other).
 * Switch: native_gate_join_anit (a join default).
 * Status: anit=on:sources:equal:removed:dropped:made:other. */
#define JOIN_ANIT_DEFAULT_NAME 0x31c0fb0u
#define JOIN_ANIT_STRING_COPY 0xd2310u
#define JOIN_ANIT_STATE_KEY 0x11b0u
static int join_anit_on; /* the switch: Lua setter at arming */
/* The admission's counters (main thread). */
static uint64_t join_anit_sources, join_anit_equal, join_anit_removed, join_anit_dropped, join_anit_made,
        join_anit_other;
#ifndef JOIN_OWN_PLATFORM
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: native_calls.rs */
static unsigned char *join_anit_make_native(uint32_t cls, unsigned char *target, unsigned flag) {
    unsigned char *l = (unsigned char *)join_fobj_alloc_native(0x28);
    if (!l) {
        return NULL;
    }
    ((void *(*)(void *, void *, unsigned char))(
            void *)(X4P(cls == JOIN_ANIT_FENCE_VT ? JOIN_ANIL_FENCE_CTOR : JOIN_ANIL_COCKPIT_CTOR)))(
            l, target, (unsigned char)flag);
    return l;
}
static void join_anit_delete_native(unsigned char *l) {
    void **vt = *(void ***)l;
    ((void (*)(void *, int))vt[0])(l, 1);
}
static uint64_t join_anit_key_native(unsigned char *l) {
    void **vt = *(void ***)l;
    const uint64_t *k = ((const uint64_t *(*)(void *))vt[JOIN_ANIT_STATE_KEY / 8u])(l);
    uint64_t key = 0;
    return k && join_read(k, &key, 8) ? key : 0;
}
static void join_anit_name_native(unsigned char *seq, unsigned char *event) {
    uintptr_t tmpl = 0, named = 0;
    const unsigned char *name = X4P(JOIN_ANIT_DEFAULT_NAME);
#ifndef JW_PLANT_R10_NAME
    if (join_read(seq + 0x48, &tmpl, 8) && tmpl && join_read((unsigned char *)tmpl + 0x140, &named, 8) &&
        named) {
        void **vt = *(void ***)named;
        name = ((const unsigned char *(*)(void *))vt[2])((void *)named);
    }
#endif
    memcpy(event + 0x20, name, 8);
    ((void (*)(void *, const void *))(void *)(X4P(JOIN_ANIT_STRING_COPY)))(event + 0x28, name + 8);
}
#endif
/* tests replace them */
typedef unsigned char *(*join_anit_make_fn)(uint32_t, unsigned char *, unsigned);
static join_anit_make_fn join_anit_make = join_anit_make_native;
typedef void (*join_anit_delete_fn)(unsigned char *);
static join_anit_delete_fn join_anit_delete = join_anit_delete_native;
typedef uint64_t (*join_anit_key_fn)(unsigned char *);
static join_anit_key_fn join_anit_key = join_anit_key_native;
typedef void (*join_anit_name_fn)(unsigned char *, unsigned char *);
static join_anit_name_fn join_anit_name = join_anit_name_native;
#endif
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: admit/anit.rs */
/* The session's ticks and the joiner's, both sorted by (portable, time): the portables whose times differ (at
 * most cap) and, in *equal, the count of those alike. */
static uint32_t join_anit_plan(const join_evqt_rec *s, uint32_t ns, const join_evqt_rec *j, uint32_t nj,
                               uint64_t *out, uint32_t cap, uint64_t *equal) {
    uint32_t a = 0, c = 0, n = 0;
    while (a < ns || c < nj) {
        const uint64_t p =
                a < ns && (c >= nj || s[a].portable <= j[c].portable) ? s[a].portable : j[c].portable;
        uint32_t a1 = a, c1 = c;
        while (a1 < ns && s[a1].portable == p) {
            ++a1;
        }
        while (c1 < nj && j[c1].portable == p) {
            ++c1;
        }
        int same = a1 - a == c1 - c;
        for (uint32_t k = 0; same && k < a1 - a; k++) {
#ifdef JW_PLANT_ANPLAN
            same = s[a + k].portable == j[c + k].portable;
#else
            same = s[a + k].time == j[c + k].time;
#endif
        }
        if (same) {
            ++*equal;
        } else if (n < cap) {
            out[n++] = p;
        }
        a = a1;
        c = c1;
    }
    return n;
}
/* The session's listener record of a tick (a keyed source's PAYLOAD record of type 19 at that time, a known
 * class); NULL: none. */
static const join_evqt_rec *join_anit_partner(const join_tables *s, uint64_t portable, uint64_t time) {
    uint32_t lo = 0, hi = s->nevqt;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (s->evqt[mid].portable < portable) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (uint32_t i = lo; i < s->nevqt && s->evqt[i].portable == portable; i++) {
        const join_evqt_rec *r = &s->evqt[i];
#ifdef JW_PLANT_ANPAYLOAD
        if ((r->flags & JOIN_EVQT_PAYLOAD) && r->type == JOIN_ANIT_TYPE && r->time == time &&
#else
        if (r->flags == JOIN_EVQT_PAYLOAD && r->type == JOIN_ANIT_TYPE && r->time == time &&
#endif
            join_anit_class(r->cls)) {
            return r;
        }
    }
    return NULL;
}
#ifndef JOIN_OWN_PLATFORM
/* The search for a part sequence whose unit is in the state with this key (the first one found). */
typedef struct {
    uint64_t key;
    unsigned char *seq;
} join_anit_find;
static void join_anit_find_one(void *ctx, uint32_t part, unsigned char *seq) {
    join_anit_find *f = (join_anit_find *)ctx;
    join_anis_rec r;
    unsigned char *unit = NULL, *now = NULL, *state;
    (void)part;
    if (f->seq || !join_anis_read_unit(seq, &r, &unit) || !unit) {
        return;
    }
    if ((state = join_anis_state_of(unit, f->key)) && join_read(unit + 0x28, &now, 8) && now == state) {
#ifdef JW_PLANT_ANSTATE
        f->seq = NULL;
#else
        f->seq = seq;
#endif
    }
}
/* ANIT into the joiner, after EVQT: per keyed source, the session's pending animation ticks where they
 * differ. */
static void join_admit_anit(const join_tables *s, const join_tables *mine) {
    join_anit_sources = join_anit_equal = join_anit_removed = join_anit_dropped = join_anit_made =
            join_anit_other = 0;
    if (!join_anit_on) {
        return;
    }
    enum {
        CAP = 8192
    };
    static join_evqt_rec st[CAP], jt[CAP];
    static uint64_t diff[CAP];
    uint32_t ns = 0, nj = 0;
    for (uint32_t i = 0; i < s->nevqt && ns < CAP; i++) {
        if (s->evqt[i].cls == JOIN_ANIT_EVENT && !s->evqt[i].flags) {
            st[ns++] = s->evqt[i];
        }
    }
    uint64_t count = 0;
    unsigned char *node = NULL;
    if (join_read(join_evq_at(JOIN_EVQ_COUNT), &count, 8) && count &&
        join_read(join_evq_at(JOIN_EVQ_LEFT), &node, 8)) {
        for (uint64_t i = 0; i < count && i < 200000u && node && nj < CAP; i++, node = join_evq_next(node)) {
            unsigned char *src = NULL, *q = NULL, *e = NULL;
            uint64_t m = 0;
            if (!join_read(node + 0x28, &src, 8) || !src || !join_read(src + 0x20, &q, 8) || !q ||
                !join_read(q + 0x28, &m, 8) || !join_read(q + 0x20, &e, 8)) {
                continue;
            }
            const uint64_t portable = join_srcs_portable(src);
            for (uint32_t k = 0; k < m && k < 4096u && e && nj < CAP; k++, e = join_evq_next(e)) {
                unsigned char *ev = NULL;
                uintptr_t v = 0;
                join_evqt_rec r;
                memset(&r, 0, sizeof(r));
                if (!join_read(e + 0x28, &ev, 8) || !ev || !join_read(ev, &v, 8) ||
                    !join_read(e + 0x20, &r.time, 8)) {
                    break;
                }
                if (v != (uintptr_t)X4P(JOIN_ANIT_EVENT)) {
                    continue;
                }
                if (!portable) {
#ifdef JW_PLANT_ANKEYLESS
                    join_anit_other += 2;
                    continue;
#else
                    ++join_anit_other;
                    continue;
#endif
                }
                r.portable = portable;
                r.cls = JOIN_ANIT_EVENT;
                r.index = k;
                jt[nj++] = r;
            }
        }
    }
    if (nj > 1) {
        qsort(jt, nj, sizeof(*jt), join_evqt_cmp);
    }
    const uint32_t nd = join_anit_plan(st, ns, jt, nj, diff, CAP, &join_anit_equal);
    for (uint32_t d = 0; d < nd; d++) {
        const uint64_t portable = diff[d];
        unsigned char *o = join_object(join_runtime_of(mine, portable));
        ++join_anit_sources;
        if (!o) {
            ++join_anit_other;
            continue;
        }
        unsigned char *made[8], *seqs[8];
        uint64_t keys[8], times[8];
        uint32_t nm = 0;
        int ok = 1;
        for (uint32_t i = 0; i < ns && ok; i++) {
            if (st[i].portable != portable) {
                continue;
            }
            const join_evqt_rec *pr = join_anit_partner(s, portable, st[i].time);
#ifdef JW_PLANT_ANLIMIT
            unsigned char *l = pr && nm < 7u ? join_anit_make(pr->cls, o, pr->index) : NULL;
#else
            unsigned char *l = pr && nm < 8u ? join_anit_make(pr->cls, o, pr->index) : NULL;
#endif
            if (!l) {
                ok = 0;
                break;
            }
            join_anit_find f = {join_anit_key(l), NULL};
            if (f.key) {
                (void)join_anis_walk(o, join_anit_find_one, &f);
            }
            made[nm] = l;
            keys[nm] = f.key;
            seqs[nm] = f.seq;
            times[nm] = st[i].time;
            ++nm;
            if (!f.key || !f.seq) {
                ok = 0;
            }
        }
        if (!ok) {
#ifdef JW_PLANT_ANCLEAN
            for (uint32_t k = 1; k < nm; k++) {
                join_anit_delete(made[k]);
#else
            for (uint32_t k = 0; k < nm; k++) {
                join_anit_delete(made[k]);
#endif
            }
            ++join_anit_other;
            continue;
        }
        uint32_t own = 0;
        for (uint32_t k = 0; k < nj; k++) {
            own += jt[k].portable == portable;
        }
        if (own) {
            join_evqt_remove(o, (int)JOIN_ANIT_TYPE, -1.0);
            join_anit_removed += own;
        }
        {
            unsigned char *ls[8];
            const uint32_t nl = join_anit_listeners(o, ls, 8u);
            for (uint32_t k = 0; k < nl; k++) {
#ifdef JW_PLANT_ANDROP
                (void)ls[k];
#else
                join_srcs_drop(o, ls[k]);
#endif
                join_anit_delete(ls[k]);
                ++join_anit_dropped;
            }
        }
        for (uint32_t k = 0; k < nm; k++) {
            if (!join_srcs_register(o, JOIN_ANIT_TYPE, made[k])) {
                join_anit_delete(made[k]);
                ++join_anit_other;
                continue;
            }
            unsigned char *ev = (unsigned char *)join_fobj_alloc(JOIN_ANIT_SIZE);
            if (!ev) {
#ifdef JW_PLANT_ANKEEP
                join_anit_delete(made[k]);
#endif
                ++join_anit_other;
                continue;
            } /* the listener stays registered, as one whose tick went */
            const uintptr_t vt = (uintptr_t)X4P(JOIN_ANIT_EVENT);
            double t;
            memset(ev, 0, JOIN_ANIT_SIZE);
            memcpy(ev, &vt, 8);
            memcpy(ev + 0x18, &keys[k], 8);
            join_anit_name(seqs[k], ev);
            memcpy(&t, &times[k], 8);
#ifdef JW_PLANT_ANPOST
            join_evqt_post(o, ev, t, 0);
#else
            join_evqt_post(o, ev, t, 1);
#endif
            ++join_anit_made;
        }
    }
}
#endif
#endif

/* ---- JOIN_EVQT_DIFF rows (diagnostic) ---- */

/* After EVQT at every version 13 admission: the joiner's pending events against the session's records by
 * source, class and time. One line to the crash note: per class (at most 24) the session's alone and the
 * joiner's alone. Then JOIN_EVQT_ODD lines for the first differences (s: the session's record the joiner
 * lacks, j: the joiner's event the session had not). */
#define JOIN_EVQT_ODD 48u
#ifndef JOIN_OWN_PLATFORM
static void (*join_evqt_diff_write)(const char *, int) = crash_note_write; /* tests replace it */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: admit/anit.rs */
/* The JOIN_EVQT_DIFF line and its JOIN_EVQT_ODD lines, to the crash note. */
static void join_evqt_diff_note(const join_tables *s) {
    enum {
        CAP = 200000
    };
    join_evqt_rec *own = NULL;
    uint32_t n = 0, cap = 0;
    uint64_t count = 0;
    unsigned char *node = NULL;
    if (join_read(join_evq_at(JOIN_EVQ_COUNT), &count, 8) && count &&
        join_read(join_evq_at(JOIN_EVQ_LEFT), &node, 8)) {
        for (uint64_t i = 0; i < count && i < 200000u && node; i++, node = join_evq_next(node)) {
            unsigned char *src = NULL, *q = NULL, *e = NULL;
            uint64_t m = 0, runtime = 0;
            unsigned klass;
            if (!join_read(node + 0x28, &src, 8) || !src || !join_read(src + 8, &runtime, 8) ||
                !join_read(src + 0x20, &q, 8) || !q || !join_read(q + 0x28, &m, 8) ||
                !join_read(q + 0x20, &e, 8)) {
                continue;
            }
            const uint64_t key = runtime ? join_key(runtime, &klass) : 0;
            for (uint32_t k = 0; k < m && k < 4096u && e; k++, e = join_evq_next(e)) {
                unsigned char *ev = NULL;
                uintptr_t v = 0;
                join_evqt_rec r;
                memset(&r, 0, sizeof(r));
                if (!join_read(e + 0x28, &ev, 8) || !ev || !join_read(ev, &v, 8) ||
                    !join_read(e + 0x20, &r.time, 8)) {
                    break;
                }
                r.portable = key ? key : runtime;
#ifdef JW_PLANT_ANRAW
                r.flags = key ? 0u : JOIN_EVQT_UNMAPPED;
#else
                r.flags = key ? 0u : runtime ? JOIN_EVQT_RUNTIME : JOIN_EVQT_UNMAPPED;
#endif
                r.index = k;
                r.cls = v >= (uintptr_t)image && X4R(v) < JOIN_FLIGHT_IMAGE ? (uint32_t)(X4R(v)) : 0u;
                r.type = join_evqt_type(r.cls);
                if (n >= CAP || !JOIN_PUSH(own, n, cap, r)) {
                    break;
                }
            }
        }
    }
    if (n > 1) {
        qsort(own, n, sizeof(*own), join_evqt_cmp);
    }
    struct {
        uint32_t cls;
        uint64_t s, j;
    } by[24];
    unsigned nby = 0;
    uint64_t other_s = 0, other_j = 0, same = 0;
    char odd[JOIN_EVQT_ODD][160];
    unsigned nodd = 0;
    uint32_t a = 0, c = 0;
    while (a < s->nevqt || c < n) {
        const join_evqt_rec *x = a < s->nevqt ? &s->evqt[a] : NULL, *y = c < n ? &own[c] : NULL;
#ifdef JW_PLANT_ANSKIP
        if (x && x->flags == JOIN_EVQT_PAYLOAD) {
#else
        if (x && (x->flags & JOIN_EVQT_PAYLOAD)) {
#endif
            ++a;
            continue;
        }
        int d; /* <0 the session's alone, >0 the joiner's alone, 0 both */
        if (!x) {
            d = 1;
        } else if (!y) {
            d = -1;
        } else if (x->portable != y->portable) {
            d = x->portable < y->portable ? -1 : 1;
        } else if (x->cls != y->cls) {
            d = x->cls < y->cls ? -1 : 1;
        } else if (x->time != y->time) {
            double p, q;
            memcpy(&p, &x->time, 8);
            memcpy(&q, &y->time, 8);
            d = p < q ? -1 : p > q ? 1 : (x->time < y->time ? -1 : 1);
        } else {
#ifdef JW_PLANT_ANINDEX
            d = x->index == y->index ? 0 : 1;
#else
            d = 0;
#endif
        }
        if (!d) {
            ++same;
            ++a;
            ++c;
            continue;
        }
        const join_evqt_rec *r = d < 0 ? x : y;
        unsigned k = 0;
        while (k < nby && by[k].cls != r->cls) {
            ++k;
        }
#ifdef JW_PLANT_ANCLASS
        if (k == nby && nby < 23u) {
#else
        if (k == nby && nby < 24u) {
#endif
            by[nby].cls = r->cls;
            by[nby].s = by[nby].j = 0;
            ++nby;
        }
        if (k < nby) {
            if (d < 0) {
                ++by[k].s;
            } else {
                ++by[k].j;
            }
        } else if (d < 0) {
            ++other_s;
        } else {
            ++other_j;
        }
#ifdef JW_PLANT_ANODD
        if (nodd + 1 < JOIN_EVQT_ODD) {
#else
        if (nodd < JOIN_EVQT_ODD) {
#endif
            double t;
            memcpy(&t, &r->time, 8);
            snprintf(
                    odd[nodd++], sizeof(odd[0]),
                    "[X4LAN] NATIVE_GATE JOIN_EVQT_ODD side=%c id=%016llx flags=%x cls=%x type=%u index=%u time=%.6f\r\n",
                    d < 0 ? 's' : 'j', (unsigned long long)r->portable, r->flags, r->cls, r->type, r->index,
                    t);
        }
        if (d < 0) {
            ++a;
        } else {
            ++c;
        }
    }
    char out[2048];
    size_t at = (size_t)snprintf(
            out, sizeof(out),
            "[X4LAN] NATIVE_GATE JOIN_EVQT_DIFF session=%u joiner=%u same=%llu other=%llu:%llu", s->nevqt, n,
            (unsigned long long)same, (unsigned long long)other_s, (unsigned long long)other_j);
    for (unsigned k = 0; k < nby && at + 48 < sizeof(out); k++) {
        at += (size_t)snprintf(out + at, sizeof(out) - at, " %x:%llu:%llu", by[k].cls,
                               (unsigned long long)by[k].s, (unsigned long long)by[k].j);
    }
    at += (size_t)snprintf(out + at, sizeof(out) - at, "\r\n");
    join_evqt_diff_write(out, (int)at);
    for (unsigned k = 0; k < nodd; k++) {
        join_evqt_diff_write(odd[k], (int)strlen(odd[k]));
    }
    free(own);
}
#endif
#endif
