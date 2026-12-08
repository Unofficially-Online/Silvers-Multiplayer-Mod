/* Quiet cells: the region pass asks X4 only for the cell entries it would act on.
 * X4 walks every region of the cluster for every cell entry on every pass, mostly to find nothing to do.
 * The gate answers that first with X4's own arithmetic, instruction for instruction, and skips quiet ones.
 * Turn on: native_gate_quiet_cells = true, or 'check'; on in every session; needs native_gate_region_reader.
 * Limits: in 'check' a quiet entry that X4 changes after all switches the skip off for the session.
 * History: docs/native/history/quiet_cells.md */

/* How it works.
 * The region camera's stub of X4's generation call (rc_fs_generate) asks qc_generate first. Each region's
 * bounds, transform and fields are read once per pass of a store, through X4's own functions. An entry is
 * quiet when every field of its level is near exactly where it is present; X4 is then not called. The box
 * test, the near test and the map walk are X4's SSE instructions, operation for operation: keep them so.
 * A part of the region camera by include: it uses that module's facts and store readers. */

/* Entry points (callers in determinism/attention/region_camera.h unless named).
 *   qc_generate(native, reader, entry, ...)  rc_fs_table, the stub of X4's call: each entry, region thread
 *   qc_new_pass()            rc_fs_pass, a new pass of a store
 *   qc_reset()               rc_arm, at the arming
 *   qc_mode                  set by lua_region_camera (region_camera_lua.h): QC_SKIP or QC_CHECK
 *   qc_status(out, size)     lua_quiet_cells_status (lua/quiet_cells_lua.h): the QUIET_CELLS status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_quiet_cells  true (default): skip quiet entries; 'check': X4 is called for every entry and a
 *                            quiet one is compared before and after (bad=)
 * No stop reason of its own: a difference in 'check' switches the skip off (fault=). */

#pragma once
#include <emmintrin.h>

/* ---- X4's data and our limits ---- */

enum {
    QC_OFF,
    QC_CHECK,
    QC_SKIP
};
#define QC_REGIONS 512u /* regions of one cluster's list */
#define QC_FIELDS 8192u /* fields of all those regions */
#define QC_KEYS 64u /* keys of an entry's map compared in check mode */
/* an entry's map of fields: head here, root +8; a node: left +8, right +0x10, key +0x20 */
#define QC_E_MAP 0x10u
#define QC_E_COUNT 0x38u /* its size */
#define QC_E_MAP2 0x8a0u /* the second map (0xee66a0 erases from both), its size +0x28 */
#define QC_E_ZONE 0x8e0u
#define QC_E_LOCK 0x8f0u

/* ---- State (the region thread, under the try-lock qc_busy; counters interlocked) ---- */

typedef struct {
    const unsigned char *field;
    int32_t level;
    float radius;
    int makes;
} qc_field_t;
typedef struct {
    unsigned char *region;
    __m128 pos, col0, col1, col2, lo, hi; /* its transform (0x3dde10) as the box test uses it; its bounds */
    unsigned first, count;
    int listed; /* its fields in qc_fields, read at the first cell inside it */
} qc_region_t;
static int qc_mode;
static volatile LONG qc_fault;
static volatile LONG64 qc_epoch; /* a new pass of a store, or the pass gave way: everything read again */
static struct {
    LONG64 epoch, gave_way;
    unsigned char *const *begin, *const *end;
    int usable;
    unsigned regions, fields;
    unsigned levels;
} qc_cache;
#define QC_LEVELS 8u
/* A level of the pass's store: the regions with a field of that level, and those of them in reach of its
 * window of cells. */
typedef struct {
    int32_t s;
    unsigned all, close;
    __m128 camera, reach;
    uint16_t any[QC_REGIONS], near_by[QC_REGIONS];
} qc_level_t;
static qc_level_t qc_levels[QC_LEVELS];
static int qc_every_region; /* tests only: every entry against every region, as before */
static unsigned (*qc_count_test)(int32_t s); /* tests only: a level's number of entries */
static qc_region_t qc_regions[QC_REGIONS];
static qc_field_t qc_fields[QC_FIELDS];
static volatile LONG64 qc_asked, qc_quiet, qc_skipped, qc_active, qc_active_same, qc_bad, qc_builds,
        qc_no_reader, qc_no_room, qc_no_list, qc_field_reads;
static volatile LONG qc_most_regions, qc_most_fields, qc_busy;
static volatile LONG64 qc_contended;
typedef void *(*qc_bounds_fn)(void *);
typedef void *(*qc_transform_fn)(void *, void *, void *, uint32_t);
typedef unsigned char (*qc_makes_fn)(void *);
typedef float (*qc_size_fn)(void *);
static qc_transform_fn qc_transform_test; /* tests only: in place of 0x3dde10 */
static CRITICAL_SECTION *qc_list_lock_test; /* tests only: in place of 0x3946a30 */
static const float *const *qc_radii_test; /* tests only: in place of the radii table's {begin, end} */

/* ---- The regions of a pass ---- */

static void qc_reset(void) {
    qc_mode = QC_OFF;
    qc_fault = 0;
    qc_epoch = 0;
    memset(&qc_cache, 0, sizeof(qc_cache));
    qc_asked = qc_quiet = qc_skipped = qc_active = qc_active_same = qc_bad = qc_builds = qc_no_reader =
            qc_no_room = qc_no_list = qc_field_reads = 0;
    qc_most_regions = qc_most_fields = 0;
    qc_busy = 0;
    qc_contended = 0;
}
/* A new pass of a store begins. (The pass's registration given up and taken again, a publish in between, is
 * rc_fs_gave_way: both make the next entry read the regions again.) */
static void qc_new_pass(void) {
    InterlockedIncrement64(&qc_epoch);
}
/* The regions of this pass: bounds and transform of each, as 0xee7410..0xee74aa reads them (once here, per
 * entry there). */
static int qc_build(unsigned char *const *begin, unsigned char *const *end) {
    qc_cache.epoch = qc_epoch;
    qc_cache.gave_way = rc_fs_gave_way;
    qc_cache.begin = begin;
    qc_cache.end = end;
    qc_cache.usable = 0;
    qc_cache.regions = 0;
    qc_cache.fields = 0;
    qc_cache.levels = 0;
    InterlockedIncrement64(&qc_builds);
    if (!begin || end < begin) {
        InterlockedIncrement64(&qc_no_list);
        return 0;
    }
    if ((size_t)(end - begin) > QC_REGIONS) {
        InterlockedIncrement64(&qc_no_room);
        return 0;
    }
    const qc_transform_fn transform =
            qc_transform_test ? qc_transform_test : (qc_transform_fn)(void *)(X4P(RCF_QUIET_TRANSFORM));
    for (unsigned char *const *p = begin; p < end; p++) {
        qc_region_t *const r = &qc_regions[qc_cache.regions];
        unsigned char *const region = *p;
        if (!region) {
            InterlockedIncrement64(&qc_no_list);
            return 0;
        }
        const float *const bounds = ((qc_bounds_fn)rc_fill_slot(region, 0x1498))(region);
        if (!bounds) {
            InterlockedIncrement64(&qc_no_list);
            return 0;
        }
        /* 0xee7422..0xee744d: position 0, the three unit rows; then 0x3dde10(region, &transform, NULL, 0). */
        _Alignas(16) float t[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        transform(region, t, NULL, 0);
        const __m128 a = _mm_load_ps(t + 4), b = _mm_load_ps(t + 8), c = _mm_load_ps(t + 12);
        const __m128 ab = _mm_unpacklo_ps(a, b), ab2 = _mm_unpackhi_ps(a, b); /* 0xee750b..0xee7518 */
        r->region = region;
        r->pos = _mm_load_ps(t);
        r->col0 = _mm_shuffle_ps(ab, c, 0xc4);
        r->col1 = _mm_shuffle_ps(ab, c, 0xde);
        r->col2 = _mm_shuffle_ps(ab2, c, 0xe4); /* 0xee7525..0xee752d */
        const __m128 extent = _mm_loadu_ps(bounds), centre = _mm_loadu_ps(bounds + 4);
        r->hi = _mm_add_ps(extent, centre);
        r->lo = _mm_sub_ps(centre, extent); /* 0xee7552..0xee755c */
        r->first = 0;
        r->count = 0;
        r->listed = 0;
        ++qc_cache.regions;
    }
    if ((LONG)qc_cache.regions > qc_most_regions) {
        qc_most_regions = (LONG)qc_cache.regions;
    }
    qc_cache.usable = 1;
    return 1;
}
/* A region's fields (0xee75b8..0xee7658: the list copied under the lock) with what 0xee7690..0xee770e reads
 * of each. */
static int qc_list(qc_region_t *r, int32_t level_unused) {
    (void)level_unused;
    CRITICAL_SECTION *const lock =
            qc_list_lock_test ? qc_list_lock_test : (CRITICAL_SECTION *)(void *)(X4P(RCF_QUIET_LIST_LOCK));
    const float *const *const radii =
            qc_radii_test ? qc_radii_test : *(const float *const *const *)(X4P(RC_FILL_RADII));
    r->first = qc_cache.fields;
    r->count = 0;
    EnterCriticalSection(lock);
    unsigned char *const *const begin = *(unsigned char *const *const *)(r->region + X4_OFF_REGION_FIELDS),
                                *const *const end = *(
                                        unsigned char *const *const *)(r->region + X4_OFF_REGION_FIELDS_END);
    const size_t n = begin && end > begin ? (size_t)(end - begin) : 0;
    if (n > QC_FIELDS - qc_cache.fields) {
        LeaveCriticalSection(lock);
        InterlockedIncrement64(&qc_no_room);
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        qc_fields[r->first + i].field = begin[i];
    }
    LeaveCriticalSection(lock);
    for (size_t i = 0; i < n; i++) {
        qc_field_t *const f = &qc_fields[r->first + i];
        unsigned char *const field = (unsigned char *)(uintptr_t)f->field;
        f->level = 0;
        f->radius = 0;
        f->makes = 0;
        if (!field) {
            return 0;
        }
        InterlockedIncrement64(&qc_field_reads);
        if (!((qc_makes_fn)rc_fill_slot(field, 0xe0))(field)) {
            continue; /* 0xee7690 */
        }
        const float size = ((qc_size_fn)rc_fill_slot(field, 0x20))(field); /* 0xee76ab */
        const float *row = radii[0], *const last = radii[1];
        if (row == last) {
            return 0; /* no rows: X4 would read before the table */
        }
        while (row != last && !_mm_comige_ss(_mm_set_ss(size), _mm_set_ss(*row))) {
            row += 5; /* comiss size, [row]; jae */
        }
        if (row == last) {
            row = last - 5;
        }
        memcpy(&f->level, row + 4, 4);
        f->radius = row[1];
        f->makes = 1; /* [row+0x10] (int), [row+4] */
    }
    r->count = (unsigned)n;
    qc_cache.fields += (unsigned)n;
    r->listed = 1;
    if ((LONG)qc_cache.fields > qc_most_fields) {
        qc_most_fields = (LONG)qc_cache.fields;
    }
    return 1;
}

/* ---- An entry's map ---- */

/* The field is a key of the entry's map: 0xee7791..0xee77c3. */
static inline int qc_present(const unsigned char *entry, const unsigned char *field) {
    const unsigned char *const head = entry + QC_E_MAP, *found = head,
                               *node = *(const unsigned char *const *)(head + 8);
    while (node) {
        if (*(const uintptr_t *)(node + 0x20) < (uintptr_t)field) {
            node = *(const unsigned char *const *)(node + 0x10);
        } else {
            found = node;
            node = *(const unsigned char *const *)(node + 8);
        }
    }
    return found != head && !((uintptr_t)field < *(const uintptr_t *)(found + 0x20));
}

/* ---- A level's regions ---- */

/* The entries of the store's level s (a window of (2n+1)^3 cells around the camera's). 0: not known. */
static unsigned qc_level_entries(int32_t s) {
    if (qc_count_test) {
        return qc_count_test(s);
    }
    unsigned char *const store = rc_fs_store_of((unsigned)rc_fs_current);
    if (!store) {
        return 0;
    }
    RC_FS_LEVELS(store, level) {
        int32_t key;
        memcpy(&key, level + 0x20, 4);
        if (key != s) {
            continue;
        }
        unsigned char *const begin = *(unsigned char **)(level + 0x28), *const end =
                                                                                *(unsigned char **)(level +
                                                                                                    0x30);
        return begin && end > begin ? (unsigned)((size_t)(end - begin) / RC_FS_ENTRY) : 0;
    }
    return 0;
}
/* The regions an entry of level s is asked about, chosen once per pass; NULL: a list could not be read (X4
 * is asked). */
static const qc_level_t *qc_level(int32_t s, __m128 camera, __m128 half) {
    for (unsigned i = 0; i < qc_cache.levels; i++) {
        if (qc_levels[i].s == s && (_mm_movemask_ps(_mm_cmpeq_ps(qc_levels[i].camera, camera)) & 7) == 7) {
            return &qc_levels[i];
        }
    }
    if (qc_cache.levels == QC_LEVELS) {
        return NULL;
    }
    qc_level_t *const l = &qc_levels[qc_cache.levels];
    l->s = s;
    l->all = l->close = 0;
    l->camera = camera;
    const unsigned entries = qc_level_entries(s);
    unsigned n = 0;
    while (n < 64u && (2u * n + 1u) * (2u * n + 1u) * (2u * n + 1u) < entries) {
        ++n;
    }
    const int window = entries && (2u * n + 1u) * (2u * n + 1u) * (2u * n + 1u) == entries;
    /* The window's cells lie within n cells of the camera's own on each axis; one cell more is allowed for.
     * A region's box is asked in its own axes: there the cube reaches as far as its three axes' parts add up
     * to (rounded up, with 100 m). */
    const float reach = window ? (float)(n + 1u) * 2000.0f * (float)s : -1.0f;
    l->reach = _mm_set1_ps(reach);
    const __m128 sign = _mm_set1_ps(-0.0f),
                 slack = _mm_add_ps(_mm_set1_ps(100.0f), _mm_mul_ps(half, _mm_set1_ps(1.0001f)));
    for (unsigned i = 0; i < qc_cache.regions; i++) {
        qc_region_t *const r = &qc_regions[i];
        if (!r->listed && !qc_list(r, s)) {
            qc_cache.usable = 0;
            return NULL;
        }
        unsigned makes = 0;
        for (unsigned k = 0; k < r->count && !makes; k++) {
            makes = qc_fields[r->first + k].makes && qc_fields[r->first + k].level == s;
        }
        if (!makes) {
            continue;
        }
        l->any[l->all++] = (uint16_t)i;
        const __m128 d = _mm_sub_ps(camera, r->pos);
        const __m128 y = _mm_mul_ps(_mm_shuffle_ps(d, d, 0xd5), r->col1),
                     z = _mm_mul_ps(_mm_shuffle_ps(d, d, 0xea), r->col2);
        const __m128 local = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(d, d, 0xc0), r->col0), y), z);
        const __m128 spread =
                _mm_add_ps(_mm_add_ps(_mm_andnot_ps(sign, r->col0), _mm_andnot_ps(sign, r->col1)),
                           _mm_andnot_ps(sign, r->col2));
        const __m128 bound = _mm_add_ps(slack, _mm_mul_ps(spread, _mm_set1_ps(reach * 1.0001f)));
        if (window && ((_mm_movemask_ps(_mm_cmpnlt_ps(r->lo, _mm_add_ps(bound, local))) & 7) ||
                       (_mm_movemask_ps(_mm_cmpnlt_ps(_mm_sub_ps(local, bound), r->hi)) & 7))) {
            continue;
        }
        l->near_by[l->close++] = (uint16_t)i;
    }
    ++qc_cache.levels;
    return l;
}

/* ---- The answer (X4's arithmetic: keep every intrinsic and its order) ---- */

/* 1: X4's 0xee7290 would return from its region walk with nothing to do for this entry. 0: it would act, or
 * not known. */
static int qc_entry_quiet(unsigned char *entry, const float *camera, unsigned char *const *const *list,
                          int32_t s) {
    if (!list) {
        return 0;
    }
    unsigned char *const *const begin = list[0], *const *const end = list[1];
    if (begin == end) {
        return 1; /* 0xee73b4: no region, straight out */
    }
    if (qc_cache.epoch != qc_epoch || qc_cache.gave_way != rc_fs_gave_way || qc_cache.begin != begin ||
        qc_cache.end != end) {
        qc_build(begin, end);
    }
    if (!qc_cache.usable) {
        return 0;
    }
    /* 0xee73bd..0xee73fd: s as a float; 2000 s; 1000 s; 1000 s * 1.7320508. */
    const __m128 fs = _mm_cvtepi32_ps(_mm_cvtsi32_si128(s));
    const __m128 step =
            _mm_shuffle_ps(_mm_mul_ss(fs, _mm_set_ss(2000.0f)), _mm_mul_ss(fs, _mm_set_ss(2000.0f)), 0);
    const __m128 reach = _mm_mul_ss(fs, _mm_set_ss(1000.0f));
    const __m128 half = _mm_shuffle_ps(_mm_mul_ss(reach, _mm_set_ss(1.7320508f)),
                                       _mm_mul_ss(reach, _mm_set_ss(1.7320508f)), 0);
    int32_t cell[4] = {0, 0, 0, 0};
    memcpy(cell, entry, 12);
    /* 0xee74cf..0xee74f9 (and 0xee7721..0xee7745): x, y, z, 0 as floats, times 2000 s. */
    const __m128 centre =
            _mm_mul_ps(_mm_cvtepi32_ps(_mm_loadu_si128((const __m128i *)(const void *)cell)), step);
    int quiet = 1, distance_known = 0;
    __m128 distance = _mm_setzero_ps();
    const uint16_t *pick = NULL;
    unsigned picks = qc_cache.regions;
    if (!qc_every_region) {
        const __m128 at = _mm_loadu_ps(camera);
        const qc_level_t *const l = qc_level(s, at, half);
        if (!l) {
            return 0;
        }
        const __m128 away = _mm_andnot_ps(_mm_set1_ps(-0.0f), _mm_sub_ps(at, centre));
        const int inside = (_mm_movemask_ps(_mm_cmple_ps(away, l->reach)) & 7) ==
                           7; /* never without a window (reach -1) */
        pick = inside ? l->near_by : l->any;
        picks = inside ? l->close : l->all;
    }
    uint64_t keys;
    memcpy(&keys, entry + QC_E_COUNT, 8);
    for (unsigned i = 0; i < picks && quiet; i++) {
        qc_region_t *const r = &qc_regions[pick ? pick[i] : i];
        /* 0xee74fd..0xee754f: the centre in the region's frame. */
        const __m128 d = _mm_sub_ps(centre, r->pos);
        const __m128 y = _mm_mul_ps(_mm_shuffle_ps(d, d, 0xd5), r->col1),
                     z = _mm_mul_ps(_mm_shuffle_ps(d, d, 0xea), r->col2);
        const __m128 local = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(d, d, 0xc0), r->col0), y), z);
        /* 0xee755f..0xee7588: low < local + half and local - half < high, on x, y and z. */
        if ((_mm_movemask_ps(_mm_cmplt_ps(r->lo, _mm_add_ps(half, local))) & 7) != 7) {
            continue;
        }
        if ((_mm_movemask_ps(_mm_cmplt_ps(_mm_sub_ps(local, half), r->hi)) & 7) != 7) {
            continue;
        }
        if (!r->listed && !qc_list(r, s)) {
            quiet = 0;
            qc_cache.usable = 0;
            break;
        }
        for (unsigned k = 0; k < r->count; k++) {
            const qc_field_t *const f = &qc_fields[r->first + k];
            if (!f->makes || f->level != s) {
                continue; /* 0xee7698, 0xee76db */
            }
            if (!distance_known) {
                /* 0xee7749..0xee776b: (camera - centre)^2, x + (y + z). */
                const __m128 v = _mm_sub_ps(_mm_loadu_ps(camera), centre), sq = _mm_mul_ps(v, v);
                distance = _mm_add_ss(sq, _mm_add_ss(_mm_shuffle_ps(sq, sq, 1), _mm_shuffle_ps(sq, sq, 2)));
                distance_known = 1;
            }
            /* 0xee7712..0xee7776: (1000 s + the row's radius)^2 above the distance. */
            const __m128 radius = _mm_add_ss(reach, _mm_set_ss(f->radius));
            const int near_field = _mm_comigt_ss(_mm_mul_ss(radius, radius), distance);
            /* 0xee7787..0xee77c9: the map walk under the entry's lock (taken and left per field, as X4 does:
             * never held across another lock). */
            int present = 0; /* an empty map holds nothing */
            if (keys || qc_every_region) {
                EnterCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
                present = qc_present(entry, f->field);
                LeaveCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
            }
            if (near_field != present) {
                quiet = 0;
                break;
            }
        }
    }
    return quiet;
}

/* ---- Check mode ---- */

/* What a quiet entry must still be after X4's call. */
typedef struct {
    uintptr_t zone;
    uint64_t count, count2;
    unsigned keys;
    uintptr_t key[QC_KEYS];
} qc_state_t;
static void qc_walk(const unsigned char *node, qc_state_t *s, unsigned depth) {
    if (!node || depth > 64u) {
        return;
    }
    qc_walk(*(const unsigned char *const *)(node + 8), s, depth + 1u);
    if (s->keys < QC_KEYS) {
        s->key[s->keys] = *(const uintptr_t *)(node + 0x20);
    }
    ++s->keys;
    qc_walk(*(const unsigned char *const *)(node + 0x10), s, depth + 1u);
}
static void qc_state(unsigned char *entry, qc_state_t *s) {
    memset(s, 0, sizeof(*s));
    EnterCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
    s->zone = *(const uintptr_t *)(entry + QC_E_ZONE);
    s->count = *(const uint64_t *)(entry + QC_E_COUNT);
    s->count2 = *(const uint64_t *)(entry + QC_E_MAP2 + 0x28);
    qc_walk(*(const unsigned char *const *)(entry + QC_E_MAP + 8), s, 0);
    LeaveCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
}
static int qc_state_same(const qc_state_t *a, const qc_state_t *b) {
    if (a->zone != b->zone || a->count != b->count || a->count2 != b->count2 || a->keys != b->keys) {
        return 0;
    }
    for (unsigned i = 0; i < a->keys && i < QC_KEYS; i++) {
        if (a->key[i] != b->key[i]) {
            return 0;
        }
    }
    return 1;
}

/* ---- The call ---- */

/* X4's call for an entry, or not. `reader`: the pass's view cache registration is held. Returns 1 when X4
 * was not called. */
typedef uint64_t (*qc_generate_fn)(void *, void *, void *, void *, void *, uint32_t, unsigned char);
static int qc_generate(qc_generate_fn native, int reader, void *entry, void *centre, void *list, void *sector,
                       void *regions, uint32_t size, unsigned char flag, uint64_t *result) {
    if (qc_mode == QC_OFF || qc_fault) {
        return 0;
    }
    if (!reader) {
        InterlockedIncrement64(&qc_no_reader);
        return 0;
    }
    /* One pass at a time reads the regions' table (the region thread's); a second thread's call is X4's. */
    if (InterlockedCompareExchange(&qc_busy, 1, 0)) {
        InterlockedIncrement64(&qc_contended);
        return 0;
    }
    InterlockedIncrement64(&qc_asked);
    const int quiet = qc_entry_quiet(entry, centre, regions, (int32_t)size);
    InterlockedExchange(&qc_busy, 0);
    InterlockedIncrement64(quiet ? &qc_quiet : &qc_active);
    if (qc_mode == QC_SKIP) {
        if (!quiet) {
            return 0;
        }
        InterlockedIncrement64(&qc_skipped);
        *result = 0;
        return 1;
    }
    qc_state_t before, after;
    qc_state(entry, &before);
    *result = native(entry, centre, list, sector, regions, size, flag);
    qc_state(entry, &after);
    const int same = qc_state_same(&before, &after);
    if (quiet && !same) {
        InterlockedIncrement64(&qc_bad);
        InterlockedCompareExchange(&qc_fault, 1, 0);
    }
    if (!quiet && same) {
        InterlockedIncrement64(&qc_active_same);
    }
    return 1;
}

/* ---- Status row ---- */

/* failures= prints the same counter as bad=: a watch reads failures=. */
static int qc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", qc_mode == QC_SKIP ? "skip" : qc_mode == QC_CHECK ? "check" : "off");
    status_int(&row, "fault", qc_fault);
    status_u64(&row, "failures", qc_bad);
    status_u64(&row, "asked", qc_asked);
    status_u64(&row, "quiet", qc_quiet);
    status_u64(&row, "skipped", qc_skipped);
    status_u64(&row, "active", qc_active);
    status_u64(&row, "active_same", qc_active_same);
    status_u64(&row, "bad", qc_bad);
    status_u64(&row, "builds", qc_builds);
    status_u64(&row, "field_reads", qc_field_reads);
    status_key(&row, "most");
    status_append_text(&row, "regions:");
    status_append_int(&row, qc_most_regions);
    status_append_text(&row, ",fields:");
    status_append_int(&row, qc_most_fields);
    status_key(&row, "none");
    status_append_text(&row, "reader:");
    status_append_u64(&row, qc_no_reader);
    status_append_text(&row, ",room:");
    status_append_u64(&row, qc_no_room);
    status_append_text(&row, ",list:");
    status_append_u64(&row, qc_no_list);
    status_u64(&row, "contended", qc_contended);
    return status_end(&row);
}
