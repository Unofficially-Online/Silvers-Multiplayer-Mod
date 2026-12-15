/* radar_walk/c_kept_warm.h: a stand-in worker (256 bucket locks and trees laid out as the maker
 * 0x10b2aa0 reads them), a stand-in maker that finds the ID under the bucket lock, and the scan's
 * loop over a vector of objects: with the module and without it the maker is asked the same objects
 * in the same order and answers the same; the trees, the units and the locks are as before; a bucket
 * another thread holds is left out (busy=). On X4.exe (a mapped copy): the call, the pins' view,
 * tamper, restore. */
#define TEST_RWARM_NODES 3000u
#define TEST_RWARM_OBJECTS 700u
static unsigned char test_rwarm_worker[RWARM_TREES + 256u * RWARM_TREE_STRIDE + 0x100u];
static uint64_t test_rwarm_nodes[TEST_RWARM_NODES][6];
static unsigned test_rwarm_node_count;
static unsigned char test_rwarm_objects[TEST_RWARM_OBJECTS][0x200];
static unsigned char test_rwarm_units[TEST_RWARM_NODES][0x80];
static void *test_rwarm_log[TEST_RWARM_OBJECTS * 2u];
static void *test_rwarm_answers[TEST_RWARM_OBJECTS * 2u];
static unsigned test_rwarm_logged;
static uint64_t test_rwarm_seed;
static uint64_t test_rwarm_rng(void) {
    uint64_t x = test_rwarm_seed;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return test_rwarm_seed = x;
}
static LPCRITICAL_SECTION test_rwarm_lock(unsigned char *worker, uint64_t id) {
    return (LPCRITICAL_SECTION)(worker + RWARM_LOCKS + (size_t)(id & 255u) * RWARM_LOCK_STRIDE);
}
static uint64_t **test_rwarm_root(unsigned char *worker, uint64_t id) {
    return (uint64_t **)(worker + RWARM_TREES + (size_t)(id & 255u) * RWARM_TREE_STRIDE + 8);
}
static void test_rwarm_insert(unsigned char *worker, uint64_t id) {
    assert(test_rwarm_node_count < TEST_RWARM_NODES);
    uint64_t *const node = test_rwarm_nodes[test_rwarm_node_count];
    memset(node, 0, 6 * sizeof(uint64_t));
    node[4] = id;
    node[5] = (uint64_t)(uintptr_t)test_rwarm_units[test_rwarm_node_count];
    test_rwarm_node_count++;
    uint64_t **at = test_rwarm_root(worker, id);
    while (*at) {
        assert((*at)[4] != id);
        at = (uint64_t **)(id < (*at)[4] ? &(*at)[1] : &(*at)[2]);
    }
    *at = node;
}
/* The maker as the module sees it: under the bucket lock, the ID's unit or NULL. */
static void *test_rwarm_maker(void *worker, void *object) {
    const uint64_t id = *(const uint64_t *)((unsigned char *)object + 8);
    LPCRITICAL_SECTION lock = test_rwarm_lock(worker, id);
    EnterCriticalSection(lock);
    const uint64_t *node = *test_rwarm_root(worker, id);
    while (node && node[4] != id) {
        node = (const uint64_t *)(id < node[4] ? node[1] : node[2]);
    }
    void *const unit = node ? (void *)(uintptr_t)node[5] : NULL;
    LeaveCriticalSection(lock);
    test_rwarm_log[test_rwarm_logged] = object;
    test_rwarm_answers[test_rwarm_logged] = unit;
    test_rwarm_logged++;
    return unit;
}
/* The scan's loop: every object of the vector that is not flagged, in order. */
static void test_rwarm_loop(void **vector) {
    for (void **p = (void **)vector[0]; p != (void **)vector[1]; p++) {
        if (!(*(uint32_t *)((unsigned char *)*p + RWARM_SKIP_FLAGS) & 0x20000u)) {
            rwarm_entry(test_rwarm_worker, *p);
        }
    }
}
static HANDLE test_rwarm_held, test_rwarm_go;
static LPCRITICAL_SECTION test_rwarm_other;
static DWORD WINAPI test_rwarm_holder(LPVOID unused) {
    (void)unused;
    EnterCriticalSection(test_rwarm_other);
    SetEvent(test_rwarm_held);
    WaitForSingleObject(test_rwarm_go, INFINITE);
    LeaveCriticalSection(test_rwarm_other);
    return 0;
}

static void test_rwarm_vectors(unsigned char *worker) {
    static uint64_t nodes_before[TEST_RWARM_NODES][6];
    memcpy(nodes_before, test_rwarm_nodes, sizeof(nodes_before));
    static unsigned char worker_before[sizeof(test_rwarm_worker)];
    rwarm_maker_test = test_rwarm_maker;
    for (unsigned trial = 0; trial < 60u; trial++) {
        /* a vector of 0..TEST_RWARM_OBJECTS objects (some twice), then the same loop with and without
         * the module */
        static void *items[TEST_RWARM_OBJECTS];
        const unsigned n = trial < 3u ? trial : (unsigned)(test_rwarm_rng() % TEST_RWARM_OBJECTS);
        for (unsigned i = 0; i < n; i++) {
            items[i] = test_rwarm_objects[test_rwarm_rng() % (trial % 2u ? TEST_RWARM_OBJECTS : 40u)];
        }
        void *vector[3] = {items, items + n, items + n};
        rwarm_vector_test = vector;
        static void *log0[TEST_RWARM_OBJECTS * 2u], *answers0[TEST_RWARM_OBJECTS * 2u];
        rwarm_mode = 0;
        test_rwarm_logged = 0;
        test_rwarm_loop(vector);
        test_rwarm_loop(vector);
        const unsigned logged = test_rwarm_logged;
        memcpy(log0, test_rwarm_log, logged * sizeof(void *));
        memcpy(answers0, test_rwarm_answers, logged * sizeof(void *));
        memcpy(worker_before, worker, sizeof(worker_before));
        rwarm_mode = 1;
        test_rwarm_logged = 0;
        test_rwarm_loop(vector);
        test_rwarm_loop(vector);
        assert(test_rwarm_logged == logged && !memcmp(log0, test_rwarm_log, logged * sizeof(void *)) &&
               !memcmp(answers0, test_rwarm_answers, logged * sizeof(void *)));
        assert(!memcmp(worker_before, worker, sizeof(worker_before)) &&
               !memcmp(nodes_before, test_rwarm_nodes, sizeof(nodes_before))); /* locks, trees: as before */
    }
    assert(rwarm_calls && rwarm_found == rwarm_calls && rwarm_batches && rwarm_warmed > 100 &&
           rwarm_levels > rwarm_warmed && !rwarm_busy);
}

static void test_rwarm_searches(unsigned char *worker, const uint64_t *ids) {
    /* every object of a long vector is searched ahead once */
    {
        static void *items[TEST_RWARM_OBJECTS];
        for (unsigned i = 0; i < TEST_RWARM_OBJECTS; i++) {
            items[i] = test_rwarm_objects[i];
        }
        void *vector[3] = {items, items + TEST_RWARM_OBJECTS, items + TEST_RWARM_OBJECTS};
        rwarm_vector_test = vector;
        unsigned with_unit = 0;
        for (unsigned i = 0; i < TEST_RWARM_OBJECTS; i++) {
            if (*(uint32_t *)(test_rwarm_objects[i] + RWARM_SKIP_FLAGS) & 0x20000u) {
                continue;
            }
            const uint64_t *node = *test_rwarm_root(worker, ids[i]);
            while (node && node[4] != ids[i]) {
                node = (const uint64_t *)(ids[i] < node[4] ? node[1] : node[2]);
            }
            with_unit += node != NULL;
        }
        const LONG64 warmed0 = rwarm_warmed;
        rwarm_mode = 1;
        test_rwarm_logged = 0;
        test_rwarm_loop(vector);
        assert((unsigned)(rwarm_warmed - warmed0) == with_unit);
    }
}

static void test_rwarm_contention(unsigned char *worker, const uint64_t *ids) {
    /* a bucket another thread holds: left out, counted, nothing waits */
    {
        void *one[1] = {test_rwarm_objects[0]};
        test_rwarm_other = test_rwarm_lock(worker, ids[0]);
        test_rwarm_held = CreateEventA(NULL, TRUE, FALSE, NULL);
        test_rwarm_go = CreateEventA(NULL, TRUE, FALSE, NULL);
        *(uint32_t *)(test_rwarm_objects[0] + RWARM_SKIP_FLAGS) = 0;
        HANDLE t = CreateThread(NULL, 0, test_rwarm_holder, NULL, 0, NULL);
        assert(t);
        WaitForSingleObject(test_rwarm_held, INFINITE);
        LONG64 warmed = 0, levels = 0, busy = 0;
        rwarm_batch(worker, one, 1, &warmed, &levels, &busy);
        assert(busy == 1 && !warmed && !levels);
        SetEvent(test_rwarm_go);
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
        CloseHandle(test_rwarm_held);
        CloseHandle(test_rwarm_go);
        rwarm_batch(worker, one, 1, &warmed, &levels, &busy);
        assert(busy == 1 && levels);
    }
}

static void test_radar_warm(void) {
    unsigned char *const worker = test_rwarm_worker;
    memset(worker, 0, sizeof(test_rwarm_worker));
    for (unsigned b = 0; b < 256u; b++) {
        InitializeCriticalSection((LPCRITICAL_SECTION)(worker + RWARM_LOCKS + b * RWARM_LOCK_STRIDE));
    }
    test_rwarm_seed = 0x6a09e667f3bcc909ull;
    test_rwarm_node_count = 0;
    uint64_t ids[TEST_RWARM_OBJECTS];
    for (unsigned i = 0; i < TEST_RWARM_OBJECTS; i++) {
        uint64_t id;
        int fresh;
        do {
            id = test_rwarm_rng() % 100000u + 1u;
            fresh = 1;
            for (unsigned k = 0; k < i; k++) {
                if (ids[k] == id) {
                    fresh = 0;
                }
            }
        } while (!fresh);
        ids[i] = id;
        memset(test_rwarm_objects[i], 0, 0x200);
        memcpy(test_rwarm_objects[i] + 8, &id, 8);
        if (test_rwarm_rng() % 11u == 0) {
            *(uint32_t *)(test_rwarm_objects[i] + RWARM_SKIP_FLAGS) = 0x20000u;
        }
        if (test_rwarm_rng() % 5u) {
            test_rwarm_insert(worker, id); /* the rest have no unit yet */
        }
    }
    for (unsigned i = 0; i < 2000u; i++) {
        const uint64_t id = 200000u + i * 50u + test_rwarm_rng() % 50u;
        test_rwarm_insert(worker, id);
    } /* others' units */
    test_rwarm_vectors(worker);
    test_rwarm_searches(worker, ids);
    test_rwarm_contention(worker, ids);
    for (unsigned b = 0; b < 256u; b++) {
        DeleteCriticalSection((LPCRITICAL_SECTION)(worker + RWARM_LOCKS + b * RWARM_LOCK_STRIDE));
    }
    rwarm_mode = 0;
    rwarm_maker_test = NULL;
    rwarm_vector_test = NULL;
    rwarm_calls = rwarm_found = rwarm_batches = rwarm_warmed = rwarm_levels = rwarm_busy = 0;
    rwarm_next = rwarm_last = rwarm_to = 0;
    puts("radar warm (synthetic): 60 vectors, the maker asked the same objects in the same order "
         "with the same answers; trees, units, locks as before; a held bucket left out");
}

static void test_rwarm_pins(void) {
    /* the scan's vector, where the scan's own load reads it: inside the image; on 9.00 the RVA the
     * sources name */
    {
        const unsigned char *const v = (const unsigned char *)rwarm_vector_at();
        assert(v > image && v < image + x4_builds[x4_build].image_size &&
               (x4_build || v == image + RWARM_VECTOR));
        const unsigned char *const load = X4P(RWARM_VECTOR_LOAD) - 3;
        assert(load[0] == 0x48 && load[1] == 0x8b && load[2] == 0x3d);
    }
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!rwarm_arm() && !strcmp(rwarm_stage, "state"));
    stats.active = 1;
    X4P(RWARM_SITE)[1] ^= 1;
    assert(!rwarm_arm() && !strcmp(rwarm_stage, "pins"));
    X4P(RWARM_SITE)[1] ^= 1;
    X4P(RWARM_MAKER)[40] ^= 1;
    assert(!rwarm_arm() && !strcmp(rwarm_stage, "pins"));
    X4P(RWARM_MAKER)[40] ^= 1;
}

static void test_radar_warm_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char before[32], view[32];
    memcpy(before, X4P(RWARM_SITE) - 8, 32);
    test_rwarm_pins();
    assert(rwarm_arm() && rwarm_installed && rwarm_mode == 1 && rwarm_vector == rwarm_vector_at());
    const unsigned char *at = X4P(RWARM_SITE);
    int32_t d;
    memcpy(&d, at + 1, 4);
    assert(at[0] == 0xe8 && at + 5 + d == rwarm_page && rwarm_page[0] == 0xff && rwarm_page[1] == 0x25 &&
           *(void **)(rwarm_page + 6) == (void *)rwarm_entry);
    assert(read_local(at - 8, view, 32) && !memcmp(view, before, 32) && rwarm_overlaps(at + 4, 1) &&
           !rwarm_overlaps(at + 5, 1) && !rwarm_overlaps(at - 1, 1));
    assert(hash_ok(X4P(GWIDE_SCAN), GWIDE_SITE - GWIDE_SCAN,
                   GWIDE_HEAD_SHA)); /* the zone sort's pin over the scan still reads X4's bytes */
    assert(rwarm_arm()); /* again: already installed */
    char out[512];
    assert(rwarm_status(out, sizeof(out)) > 0 && strstr(out, "installed=1 mode=on intact=1 stage=armed ") &&
           strstr(out, " failures=0 "));
    rwarm_check();
    assert(rwarm_intact);
    X4P(RWARM_SITE)[2] ^= 1;
    rwarm_check();
    rwarm_check();
    assert(!rwarm_intact && rwarm_failures == 1);
    rwarm_restore();
    assert(rwarm_installed && !strcmp(rwarm_stage, "restore_foreign"));
    X4P(RWARM_SITE)[2] ^= 1;
    rwarm_restore();
    assert(!rwarm_installed && rwarm_restored && !memcmp(X4P(RWARM_SITE) - 8, before, 32));
    VirtualFree(rwarm_page, 0, MEM_RELEASE);
    rwarm_page = NULL;
    rwarm_restored = 0;
    rwarm_failures = 0;
    rwarm_stage = "idle";
    rwarm_mode = 0;
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("radar warm on X4.exe: the call, the pins' view, tamper, restore PASS");
}
