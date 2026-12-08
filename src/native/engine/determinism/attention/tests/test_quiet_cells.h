/* determinism/attention/tests/test_quiet_cells.h: SYNTHETIC tests of determinism/attention/quiet_cells.h (no game runs here). Regions, fields, the radii
 * table and entries are stand-ins laid out as the code reads X4's; test_qc_native is this file's own writing of
 * 0xee7290's region walk in plain floats (not the header's intrinsics), acting on an entry the way X4 does: a field far
 * and present leaves the map, a field near and missing joins it. The tests prove the header against that stand-in and
 * its bookkeeping (one read of the regions per pass, the reader's give-way, the limits); that the stand-in is X4 is what
 * the image test's bytes and the live check mode are for. */
#undef NDEBUG
#include <assert.h>
#define TEST_QC_REGIONS 24u
#define TEST_QC_FIELDS 6u
#define TEST_QC_ENTRIES 400u
#define TEST_QC_NODES 160u /* above the fields of all regions */
typedef struct test_qc_node {
    void *up;
    struct test_qc_node *left, *right;
    void *pad;
    uintptr_t key;
} test_qc_node;
typedef struct {
    void **vt;
    float size;
    int makes;
} test_qc_field;
typedef struct {
    void **vt;
    unsigned char pad[0x278];
    float *bounds;
    test_qc_field **first, **last; /* +0x280, +0x288, +0x290 */
    float box[8];
    _Alignas(16) float transform[16];
    test_qc_field *list[TEST_QC_FIELDS];
} test_qc_region;
static void *test_qc_vt_region[0x1498 / 8 + 1], *test_qc_vt_field[0xe0 / 8 + 1];
static test_qc_region test_qc_regions[TEST_QC_REGIONS];
static test_qc_field test_qc_fields[TEST_QC_REGIONS][TEST_QC_FIELDS];
static test_qc_region *test_qc_list[TEST_QC_REGIONS + QC_REGIONS + 2];
static _Alignas(16) unsigned char test_qc_entries[TEST_QC_ENTRIES][0x920];
static test_qc_node test_qc_nodes[TEST_QC_ENTRIES][TEST_QC_NODES];
static float test_qc_radii[20]; /* four rows of five */
static const float *test_qc_radii_ends[2];
static CRITICAL_SECTION test_qc_lock;
static unsigned test_qc_transforms, test_qc_natives, test_qc_acts, test_qc_lie;
static uint64_t test_qc_seed = 0x2545f4914f6cdd1dull;
static uint64_t test_qc_rng(void) {
    uint64_t x = test_qc_seed;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return test_qc_seed = x;
}
static float test_qc_span(float lo, float hi) {
    return lo + (hi - lo) * ((float)(test_qc_rng() >> 40) * (1.0f / 16777216.0f));
}
static void *test_qc_bounds(void *region) {
    return ((test_qc_region *)region)->bounds;
}
static unsigned char test_qc_makes(void *field) {
    return (unsigned char)((test_qc_field *)field)->makes;
}
static float test_qc_size(void *field) {
    return ((test_qc_field *)field)->size;
}
static void *test_qc_transform(void *region, void *out, void *relative, uint32_t flag) {
    assert(!relative && !flag);
    ++test_qc_transforms;
    memcpy(out, ((test_qc_region *)region)->transform, 64);
    return out;
}
/* The entry's map as a plain search tree of its keys (rebuilt on every change; left +8, right +0x10, key +0x20). */
static void test_qc_map(unsigned e, const uintptr_t *keys, unsigned n) {
    unsigned char *const entry = test_qc_entries[e];
    test_qc_node *root = NULL;
    assert(n <= TEST_QC_NODES);
    for (unsigned i = 0; i < n; i++) {
        test_qc_node *const node = &test_qc_nodes[e][i], **at = &root;
        memset(node, 0, sizeof(*node));
        node->key = keys[i];
        while (*at) {
            at = keys[i] < (*at)->key ? &(*at)->left : &(*at)->right;
        }
        *at = node;
    }
    memcpy(entry + QC_E_MAP + 8, &root, 8);
    const uint64_t count = n;
    memcpy(entry + QC_E_COUNT, &count, 8);
    memcpy(entry + QC_E_MAP2 + 0x28, &count, 8);
}
static unsigned test_qc_keys(unsigned e, uintptr_t *keys) {
    uint64_t n;
    memcpy(&n, test_qc_entries[e] + QC_E_COUNT, 8);
    for (unsigned i = 0; i < n; i++) {
        keys[i] = test_qc_nodes[e][i].key;
    }
    return (unsigned)n;
}
/* 0xee7290's walk, written in plain floats; the entry changed the way X4 changes it. */
static uint64_t test_qc_native(void *entry, void *centre, void *list, void *sector, void *regions,
                               uint32_t size, unsigned char flag) {
    (void)list;
    (void)sector;
    (void)flag;
    const unsigned e = (unsigned)(((unsigned char *)entry - test_qc_entries[0]) / 0x920u);
    const float *const camera = centre;
    int32_t cell[3];
    memcpy(cell, entry, 12);
    const float fs = (float)(int32_t)size, step = fs * 2000.0f, reach = fs * 1000.0f,
                half = reach * 1.7320508f;
    const float c[3] = {(float)cell[0] * step, (float)cell[1] * step, (float)cell[2] * step};
    uintptr_t keys[TEST_QC_NODES];
    unsigned n = test_qc_keys(e, keys);
    int changed = 0;
    ++test_qc_natives;
    test_qc_region *const *const begin = ((test_qc_region *const *const *)regions)[0],
                                 *const *const end = ((test_qc_region *const *const *)regions)[1];
    for (test_qc_region *const *p = begin; p < end; p++) {
        const test_qc_region *const r = *p;
        const float *const t = r->transform, *const b = r->bounds;
        const float d[3] = {c[0] - t[0], c[1] - t[1], c[2] - t[2]};
        int inside = 1;
        for (unsigned i = 0; i < 3; i++) {
            const float local = (d[0] * t[4 + i * 4] + d[1] * t[4 + i * 4 + 1]) + d[2] * t[4 + i * 4 + 2];
            inside &= (b[4 + i] - b[i] < half + local) && (local - half < b[i] + b[4 + i]);
        }
        if (!inside) {
            continue;
        }
        for (test_qc_field **f = r->first; f < r->last; f++) {
            if (!(*f)->makes) {
                continue;
            }
            const float *row = test_qc_radii_ends[0];
            while (row != test_qc_radii_ends[1] && !((*f)->size >= *row)) {
                row += 5;
            }
            if (row == test_qc_radii_ends[1]) {
                row -= 5;
            }
            int32_t level;
            memcpy(&level, row + 4, 4);
            if (level != (int32_t)size) {
                continue;
            }
            const float radius = reach + row[1], x = camera[0] - c[0], y = camera[1] - c[1],
                        z = camera[2] - c[2];
            int near_field = radius * radius > x * x + (y * y + z * z), present = 0;
            unsigned at = 0;
            if (test_qc_lie && e == test_qc_lie - 1u) {
                near_field = !near_field; /* a stand-in that differs from the header for one entry */
            }
            for (unsigned i = 0; i < n; i++) {
                if (keys[i] == (uintptr_t)*f) {
                    present = 1;
                    at = i;
                }
            }
            if (near_field && !present && n < TEST_QC_NODES) {
                keys[n++] = (uintptr_t)*f;
                changed = 1;
            }
            if (!near_field && present) {
                keys[at] = keys[--n];
                changed = 1;
            }
        }
    }
    if (changed) {
        test_qc_map(e, keys, n);
        ++test_qc_acts;
    }
    return 0;
}
/* A world: regions with turned frames and boxes, fields of the two levels, entries around the origin, some keys. */
static void test_qc_world(unsigned regions, unsigned entries) {
    for (unsigned k = 0; k < 4; k++) {
        test_qc_radii[k * 5u] = (float)(3u - k) * 100.0f;
        test_qc_radii[k * 5u + 1u] = (float)(k + 1u) * 9000.0f;
        const int32_t level = k < 2 ? 2 : 5;
        memcpy(&test_qc_radii[k * 5u + 4u], &level, 4);
    }
    test_qc_radii_ends[0] = test_qc_radii;
    test_qc_radii_ends[1] = test_qc_radii + 20;
    test_qc_vt_region[0x1498 / 8] = (void *)test_qc_bounds;
    test_qc_vt_field[0xe0 / 8] = (void *)test_qc_makes;
    test_qc_vt_field[0x20 / 8] = (void *)test_qc_size;
    for (unsigned i = 0; i < regions; i++) {
        test_qc_region *const r = &test_qc_regions[i];
        memset(r, 0, sizeof(*r));
        r->vt = test_qc_vt_region;
        r->bounds = r->box;
        r->first = r->list;
        const unsigned n = 1u + (unsigned)(test_qc_rng() % TEST_QC_FIELDS);
        for (unsigned k = 0; k < n; k++) {
            test_qc_field *const f = &test_qc_fields[i][k];
            f->vt = test_qc_vt_field;
            f->size = test_qc_span(-50.0f, 350.0f);
            f->makes = test_qc_rng() % 5u != 0;
            r->list[k] = f;
        }
        r->last = r->list + n;
        for (unsigned k = 0; k < 3; k++) {
            r->box[k] = test_qc_span(20000.0f, 160000.0f);
            r->box[4 + k] = test_qc_span(-30000.0f, 30000.0f);
        }
        for (unsigned k = 0; k < 3; k++) {
            r->transform[k] = test_qc_span(-150000.0f, 150000.0f);
            for (unsigned j = 0; j < 3; j++) {
                r->transform[4 + k * 4 + j] = test_qc_span(-1.0f, 1.0f);
            }
        }
        test_qc_list[i] = r;
    }
    for (unsigned e = 0; e < entries; e++) {
        unsigned char *const entry = test_qc_entries[e];
        if (*(void **)(entry + QC_E_LOCK + 8)) {
            DeleteCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
        }
        memset(entry, 0, 0x920);
        InitializeCriticalSection((CRITICAL_SECTION *)(void *)(entry + QC_E_LOCK));
        const int32_t cell[3] = {(int32_t)(test_qc_rng() % 41u) - 20, (int32_t)(test_qc_rng() % 41u) - 20,
                                 (int32_t)(test_qc_rng() % 41u) - 20};
        memcpy(entry, cell, 12);
        uintptr_t keys[2];
        unsigned n = 0;
        if (test_qc_rng() % 3u == 0) {
            keys[n++] = (uintptr_t)&test_qc_fields[test_qc_rng() % regions][0];
        }
        test_qc_map(e, keys, n);
    }
}
static uint64_t test_qc_digest(unsigned entries) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned e = 0; e < entries; e++) {
        uintptr_t keys[TEST_QC_NODES];
        const unsigned n = test_qc_keys(e, keys);
        uint64_t sum = n;
        for (unsigned i = 0; i < n; i++) {
            sum += (uint64_t)keys[i] * 0x9e3779b97f4a7c15ull; /* order of insertion apart */
        }
        h = (h ^ sum) * 1099511628211ull;
    }
    return h;
}
/* Passes over every entry with a camera that moves; the gate's stub logic as rc_fs_generate has it. */
static uint64_t test_qc_run(int mode, unsigned regions, unsigned entries, unsigned passes, uint64_t seed,
                            int reader) {
    test_qc_seed = seed;
    test_qc_world(regions, entries);
    qc_reset();
    qc_mode = mode;
    test_qc_transforms = test_qc_natives = test_qc_acts = 0;
    void *list[2] = {test_qc_list, test_qc_list + regions};
    _Alignas(16) float camera[4] = {0, 0, 0, 0};
    for (unsigned pass = 0; pass < passes; pass++) {
        if (pass % 3u == 0) {
            for (unsigned k = 0; k < 3; k++) {
                camera[k] = test_qc_span(-120000.0f, 120000.0f); /* two of three passes: nothing moved */
            }
        }
        qc_new_pass();
        for (unsigned e = 0; e < entries; e++) {
            const int32_t level = e & 1u ? 5 : 2;
            uint64_t r = 0;
            if (!qc_generate(test_qc_native, reader, test_qc_entries[e], camera, NULL, NULL, list,
                             (uint32_t)level, 0, &r)) {
                test_qc_native(test_qc_entries[e], camera, NULL, NULL, list, (uint32_t)level, 0);
            }
        }
    }
    return test_qc_digest(entries);
}
/* A level's window of 7^3 cells: entries in it and outside it (the cells lie up to 20 from the cluster's middle). */
static unsigned test_qc_chosen[2];
static unsigned test_qc_count(int32_t s) {
    (void)s;
    return 343u;
}
static unsigned test_qc_odd(int32_t s) {
    (void)s;
    return 344u;
} /* no window */
static void test_quiet_cells(void) {
    const qc_transform_fn saved_transform = qc_transform_test;
    const float *const *const saved_radii = qc_radii_test;
    CRITICAL_SECTION *const saved_lock = qc_list_lock_test;
    InitializeCriticalSection(&test_qc_lock);
    qc_transform_test = test_qc_transform;
    qc_radii_test = test_qc_radii_ends;
    qc_list_lock_test = &test_qc_lock;
    assert(QC_E_LOCK + sizeof(CRITICAL_SECTION) <= 0x920u &&
           !strcmp(rc_group_names[RC_QUIET_CELLS], "quiet_cells"));
    uint64_t asked = 0, quiet = 0, skipped = 0;
    for (unsigned trial = 0; trial < 40u; trial++) {
        const unsigned regions = 1u + trial % TEST_QC_REGIONS, entries = 100u + trial * 7u, passes = 9u;
        const uint64_t seed = 0x9e3779b97f4a7c15ull * (trial + 1u);
        /* Off: X4 alone. Check: X4 asked for every entry, nothing differs. Skip: the same entries end the same. */
        const uint64_t plain = test_qc_run(QC_OFF, regions, entries, passes, seed, 1);
        const unsigned natives = test_qc_natives, acts = test_qc_acts;
        assert(natives == entries * passes && !qc_asked && !qc_builds);
        const uint64_t check = test_qc_run(QC_CHECK, regions, entries, passes, seed, 1);
        assert(check == plain && test_qc_natives == natives && test_qc_acts == acts && !qc_bad && !qc_fault &&
               qc_asked == natives && qc_quiet + qc_active == qc_asked);
        assert(qc_active == acts && !qc_active_same &&
               !qc_skipped); /* the stand-in acts exactly where the header says X4 would */
        assert(qc_builds == passes && test_qc_transforms == regions * passes &&
               (unsigned)qc_most_regions == regions); /* the regions read once per pass */
        const uint64_t was_quiet = (uint64_t)qc_quiet;
        const uint64_t skip = test_qc_run(QC_SKIP, regions, entries, passes, seed, 1);
        assert(skip == plain && test_qc_acts == acts && test_qc_natives == acts &&
               (uint64_t)qc_skipped == was_quiet && (uint64_t)qc_skipped + test_qc_natives == natives &&
               !qc_bad && !qc_fault);
        asked += natives;
        quiet += was_quiet;
        skipped += (uint64_t)qc_skipped;
        /* The same with a level's window known, with one that is none, and against every region as before 6 Dec. */
        for (unsigned way = 0; way < 3u; way++) {
            qc_count_test = way == 0 ? test_qc_count : way == 1 ? test_qc_odd : NULL;
            qc_every_region = way == 2;
            const uint64_t again = test_qc_run(QC_SKIP, regions, entries, passes, seed, 1);
            assert(again == plain && test_qc_acts == acts && test_qc_natives == acts &&
                   (uint64_t)qc_skipped == was_quiet);
            const uint64_t compared = test_qc_run(QC_CHECK, regions, entries, passes, seed, 1);
            assert(compared == plain && !qc_bad && !qc_fault && qc_active == acts);
            if (!way) {
                for (unsigned i = 0; i < qc_cache.levels; i++) {
                    test_qc_chosen[0] += qc_levels[i].all;
                    test_qc_chosen[1] += qc_levels[i].close;
                }
            }
        }
        qc_count_test = NULL;
        qc_every_region = 0;
        /* Without the pass's registration: X4's call for every entry. */
        const uint64_t bare = test_qc_run(QC_SKIP, regions, entries, passes, seed, 0);
        assert(bare == plain && test_qc_natives == natives && qc_no_reader == natives && !qc_asked &&
               !qc_skipped);
    }
    assert(quiet > asked / 2u && skipped == quiet && test_qc_chosen[1] &&
           test_qc_chosen[1] < test_qc_chosen[0]); /* the window leaves regions out */
    {
        /* A stand-in that answers one entry the other way than the header: check mode counts it, names the fault, and
         * the skip is off from then on (X4's call for every entry). */
        unsigned victim = 0;
        /* an entry the header calls quiet in the first pass */
        {
            void *list[2] = {test_qc_list, test_qc_list + 5};
            _Alignas(16) float camera[4] = {0, 0, 0, 0};
            test_qc_seed = 77;
            test_qc_world(5, 200);
            qc_reset();
            qc_mode = QC_CHECK;
            for (unsigned k = 0; k < 3; k++) {
                camera[k] = test_qc_span(-120000.0f, 120000.0f);
            }
            qc_new_pass();
            for (unsigned e = 0; e < 200u && !victim; e++) {
                /* the entry must have a field of its level in a region it is inside, or the lie changes nothing */
                test_qc_lie = e + 1u;
                qc_state_t before, after;
                qc_state(test_qc_entries[e], &before);
                uint64_t r = 0;
                const LONG64 bad = qc_bad;
                assert(qc_generate(test_qc_native, 1, test_qc_entries[e], camera, NULL, NULL, list,
                                   (uint32_t)(e & 1u ? 5 : 2), 0, &r));
                qc_state(test_qc_entries[e], &after);
                if (qc_bad != bad) {
                    victim = e + 1u;
                    assert(!qc_state_same(&before, &after) && qc_fault == 1);
                }
                test_qc_lie = 0;
            }
            assert(victim && qc_bad == 1);
            uint64_t r = 0;
            const unsigned natives = test_qc_natives;
            assert(!qc_generate(test_qc_native, 1, test_qc_entries[0], camera, NULL, NULL, list, 2, 0, &r) &&
                   test_qc_natives == natives); /* off: the caller's own call */
            char row[1024];
            assert(qc_status(row, sizeof(row)) && strstr(row, "mode=check fault=1 failures=1 ") &&
                   strstr(row, " bad=1 ") && !qc_status(row, 24));
        }
    }
    {
        /* The pass gives way to a publish: the regions are read again for the next entry. A region that moved between
         * two passes is seen at the next pass, not within one. More regions than the table: X4's call. No region: quiet. */
        test_qc_run(QC_SKIP, 3, 50, 1, 5, 1);
        void *list[2] = {test_qc_list, test_qc_list + 3};
        _Alignas(16) float camera[4] = {1, 2, 3, 0};
        uint64_t r = 0;
        const LONG64 builds = qc_builds;
        qc_generate(test_qc_native, 1, test_qc_entries[0], camera, NULL, NULL, list, 2, 0, &r);
        assert(qc_builds == builds);
        InterlockedIncrement64(&rc_fs_gave_way);
        qc_generate(test_qc_native, 1, test_qc_entries[0], camera, NULL, NULL, list, 2, 0, &r);
        assert(qc_builds == builds + 1);
        qc_new_pass();
        qc_generate(test_qc_native, 1, test_qc_entries[1], camera, NULL, NULL, list, 2, 0, &r);
        assert(qc_builds == builds + 2);
        for (unsigned i = 0; i < QC_REGIONS + 1u; i++) {
            test_qc_list[i] = &test_qc_regions[i % 3u];
        }
        void *many[2] = {test_qc_list, test_qc_list + QC_REGIONS + 1u};
        const unsigned natives = test_qc_natives;
        qc_new_pass();
        assert(!qc_generate(test_qc_native, 1, test_qc_entries[2], camera, NULL, NULL, many, 2, 0, &r) &&
               qc_no_room == 1 && test_qc_natives == natives);
        void *none[2] = {test_qc_list, test_qc_list};
        const LONG64 skipped = qc_skipped;
        qc_new_pass();
        assert(qc_generate(test_qc_native, 1, test_qc_entries[2], camera, NULL, NULL, none, 2, 0, &r) &&
               qc_skipped == skipped + 1 && test_qc_natives == natives);
        /* A second thread's call while the table is in use: X4's call, counted. */
        InterlockedExchange(&qc_busy, 1);
        assert(!qc_generate(test_qc_native, 1, test_qc_entries[2], camera, NULL, NULL, none, 2, 0, &r) &&
               qc_contended == 1);
        InterlockedExchange(&qc_busy, 0);
    }
    printf("quiet_cells (synthetic stand-in): 40 worlds, %llu of %llu entry calls quiet and not asked, the same entries with and without\n",
           (unsigned long long)skipped, (unsigned long long)asked);
    for (unsigned e = 0; e < TEST_QC_ENTRIES; e++) {
        if (*(void **)(test_qc_entries[e] + QC_E_LOCK + 8)) {
            DeleteCriticalSection((CRITICAL_SECTION *)(void *)(test_qc_entries[e] + QC_E_LOCK));
        }
    }
    DeleteCriticalSection(&test_qc_lock);
    qc_reset();
    qc_transform_test = saved_transform;
    qc_radii_test = saved_radii;
    qc_list_lock_test = saved_lock;
}
