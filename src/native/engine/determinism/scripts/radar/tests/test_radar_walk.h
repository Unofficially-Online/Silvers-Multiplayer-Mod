/* determinism/scripts/radar/radar_walk.h: random component trees walked by this file's own writing of X4's rule (0x85dbe0, read in the binary) and by
 * the module, the same vectors; check mode and a lie; and on X4.exe (a mapped copy) the call, the pins' view, tamper, restore. */
#define TEST_RWALK_OBJECTS 400u
static unsigned char test_rwalk_banks[TEST_RWALK_OBJECTS][0x300];
static void *test_rwalk_arrays[TEST_RWALK_OBJECTS * 3u];
static unsigned test_rwalk_used, test_rwalk_made, test_rwalk_asks, test_rwalk_lie;
static uint64_t test_rwalk_order, test_rwalk_seed;
static uint64_t test_rwalk_rng(void) {
    uint64_t x = test_rwalk_seed;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return test_rwalk_seed = x;
}
static unsigned char test_rwalk_accepts(void *f, void *o) {
    (void)f;
    ++test_rwalk_asks;
    test_rwalk_order = (test_rwalk_order ^ (uintptr_t)o) * 1099511628211ull;
    return (((unsigned char *)o)[8] & 1u) != 0;
}
static unsigned char test_rwalk_stops(void *f, void *o) {
    (void)f;
    ++test_rwalk_asks;
    test_rwalk_order = (test_rwalk_order ^ ((uintptr_t)o + 1u)) * 1099511628211ull;
    return (((unsigned char *)o)[8] & 2u) != 0;
}
static void test_rwalk_grow(rwalk_vector *v, void **at, void **value) {
    const size_t n = (size_t)(v->end - v->begin), room = n ? n * 2 : 1;
    assert(at == v->end);
    void **p = malloc(room * sizeof(void *));
    assert(p);
    if (n) {
        memcpy(p, v->begin, n * sizeof(void *));
    }
    free(v->begin);
    v->begin = p;
    v->end = p + n;
    v->room = p + room;
    *v->end++ = *value;
}
/* X4's rule, plainly. */
static void test_rwalk_native(void *component, rwalk_vector *out, void *accept, rwalk_descend *descend,
                              unsigned char clear) {
    const size_t bank = rwalk_bank();
    if (clear) {
        out->end = out->begin;
    }
    void **b = *(void ***)((unsigned char *)component + RWALK_CHILDREN + bank),
         **e = *(void ***)((unsigned char *)component + RWALK_CHILDREN + 8 + bank);
    for (; b != e; b++) {
        if (!*b) {
            continue;
        }
        if (descend && !descend->after && rwalk_ask(descend->filter, *b)) {
            continue;
        }
        if (rwalk_ask(accept, *b)) {
            if (test_rwalk_lie && !--test_rwalk_lie) {
                continue;
            }
            if (out->end != out->room) {
                *out->end++ = *b;
            } else {
                test_rwalk_grow(out, out->end, b);
            }
        }
        if (descend && descend->after && rwalk_ask(descend->filter, *b)) {
            continue;
        }
        test_rwalk_native(*b, out, accept, descend, 0);
    }
}
static unsigned char *test_rwalk_tree(unsigned depth, size_t bank) {
    unsigned char *const o = test_rwalk_banks[test_rwalk_made++];
    memset(o, 0, 0x300);
    memset(o + RWALK_CHILDREN, 0xee, 0x100); /* the other bank is no pointer */
    ((uint32_t *)o)[2] = (uint32_t)test_rwalk_rng();
    void *kids[40];
    unsigned n = depth < 5 ? (unsigned)(test_rwalk_rng() % (depth ? 6u : 40u)) : 0;
    for (unsigned i = 0; i < n; i++) {
        kids[i] = test_rwalk_made + 60u < TEST_RWALK_OBJECTS && test_rwalk_rng() % 9u
                          ? test_rwalk_tree(depth + 1u, bank)
                          : NULL;
    }
    void **at = &test_rwalk_arrays[test_rwalk_used];
    assert(test_rwalk_used + n <= TEST_RWALK_OBJECTS * 3u);
    memcpy(at, kids, n * sizeof(void *));
    test_rwalk_used += n;
    void **ends[2] = {at, at + n};
    memcpy(o + RWALK_CHILDREN + bank, ends, 16);
    return o;
}
static void test_radar_walk(void) {
    void *accept_vt[4] = {0, 0, 0, (void *)test_rwalk_accepts},
         *stop_vt[4] = {0, 0, 0, (void *)test_rwalk_stops};
    void **accept = accept_vt, **stop = stop_vt;
    rwalk_grow_test = test_rwalk_grow;
    rwalk_native_test = test_rwalk_native;
    uint64_t total = 0;
    for (unsigned trial = 0; trial < 300u; trial++) {
        test_rwalk_seed = 0x9e3779b97f4a7c15ull * (trial + 1u);
        test_rwalk_made = test_rwalk_used = 0;
        rwalk_bank_test = (int)(trial & 1u);
        unsigned char *const root = test_rwalk_tree(0, rwalk_bank());
        rwalk_descend how = {&stop, (unsigned char)(trial / 2u % 2u)}, *descend = trial % 5u ? &how : NULL;
        rwalk_vector a = {0}, b = {0}, c = {0};
        /* two walks into one vector, the second without clearing; then one that clears */
        test_rwalk_asks = 0;
        test_rwalk_order = 7;
        for (unsigned k = 0; k < 2; k++) {
            test_rwalk_native(root, &a, &accept, descend, 0);
        }
        const unsigned asks = test_rwalk_asks;
        const uint64_t order = test_rwalk_order;
        rwalk_mode = RWALK_ON;
        test_rwalk_asks = 0;
        test_rwalk_order = 7;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &b, &accept, descend, 0);
        }
        assert(test_rwalk_asks == asks &&
               test_rwalk_order == order); /* the same questions in the same order */
        const size_t n = (size_t)(a.end - a.begin);
        total += n;
        assert((size_t)(b.end - b.begin) == n &&
               !memcmp(a.begin ? (void *)a.begin : "", b.begin ? (void *)b.begin : "", n * sizeof(void *)));
        rwalk_mode = RWALK_CHECK;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &c, &accept, descend, 0);
        }
        assert(rwalk_mode == RWALK_CHECK && !rwalk_bad && (size_t)(c.end - c.begin) == n &&
               (!n || !memcmp(a.begin, c.begin, n * sizeof(void *))));
        rwalk_mode = RWALK_ON;
        rwalk_entry(root, &b, &accept, descend, 1);
        assert((size_t)(b.end - b.begin) == n / 2u);
        rwalk_mode = RWALK_OFF;
        rwalk_entry(root, &b, &accept, descend, 1);
        assert((size_t)(b.end - b.begin) == n / 2u);
        if (trial == 17u &&
            n) { /* a walk of X4's that answers otherwise: counted, the module off, X4's vector stands */
            rwalk_mode = RWALK_CHECK;
            test_rwalk_lie = 1;
            rwalk_entry(root, &c, &accept, descend, 1);
            assert(rwalk_bad == 1 && rwalk_mode == RWALK_OFF && rwalk_failures == 1 &&
                   !strcmp(rwalk_stage, "differs") && (size_t)(c.end - c.begin) == n / 2u - 1u);
            rwalk_bad = 0;
            rwalk_failures = 0;
            rwalk_stage = "idle";
            test_rwalk_lie = 0;
        }
        free(a.begin);
        free(b.begin);
        free(c.begin);
    }
    assert(total > 1000u && rwalk_children > rwalk_taken && rwalk_checked);
    rwalk_mode = RWALK_OFF;
    rwalk_grow_test = NULL;
    rwalk_native_test = NULL;
    rwalk_bank_test = -1;
    rwalk_walks = rwalk_children = rwalk_taken = rwalk_checked = 0;
    printf("radar walk (synthetic): 300 trees, %llu objects taken, the same vectors and questions as X4's rule\n",
           (unsigned long long)total);
}
static void test_radar_walk_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char before[32], view[32];
    memcpy(before, X4P(RWALK_SITE) - 8, 32);
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!rwalk_arm(RWALK_ON) && !strcmp(rwalk_stage, "state"));
    stats.active = 1;
    assert(!rwalk_arm(RWALK_OFF));
    X4P(RWALK_SITE)[1] ^= 1;
    assert(!rwalk_arm(RWALK_ON) && !strcmp(rwalk_stage, "pins"));
    X4P(RWALK_SITE)[1] ^= 1;
    X4P(RWALK_WALK)[40] ^= 1;
    assert(!rwalk_arm(RWALK_ON) && !strcmp(rwalk_stage, "pins"));
    X4P(RWALK_WALK)[40] ^= 1;
    assert(rwalk_arm(RWALK_CHECK) && rwalk_installed && rwalk_mode == RWALK_CHECK && rwalk_arm(RWALK_ON) &&
           rwalk_mode == RWALK_ON);
    const unsigned char *at = X4P(RWALK_SITE);
    int32_t d;
    memcpy(&d, at + 1, 4);
    assert(at[0] == 0xe8 && at + 5 + d == rwalk_page && rwalk_page[0] == 0xff && rwalk_page[1] == 0x25 &&
           *(void **)(rwalk_page + 6) == (void *)rwalk_entry);
    assert(read_local(at - 8, view, 32) && !memcmp(view, before, 32) && rwalk_overlaps(at + 4, 1) &&
           !rwalk_overlaps(at + 5, 1) && !rwalk_overlaps(at - 1, 1));
    assert(hash_ok(X4P(GWIDE_SCAN), GWIDE_SITE - GWIDE_SCAN,
                   GWIDE_HEAD_SHA)); /* the zone sort's pin over the scan still reads X4's bytes */
    char out[512];
    assert(rwalk_status(out, sizeof(out)) > 0 && strstr(out, "installed=1 mode=on intact=1 stage=armed ") &&
           strstr(out, " failures=0 "));
    rwalk_check();
    assert(rwalk_intact);
    X4P(RWALK_SITE)[2] ^= 1;
    rwalk_check();
    rwalk_check();
    assert(!rwalk_intact && rwalk_failures == 1);
    rwalk_restore();
    assert(rwalk_installed && !strcmp(rwalk_stage, "restore_foreign"));
    X4P(RWALK_SITE)[2] ^= 1;
    rwalk_restore();
    assert(!rwalk_installed && rwalk_restored && !memcmp(X4P(RWALK_SITE) - 8, before, 32));
    VirtualFree(rwalk_page, 0, MEM_RELEASE);
    rwalk_page = NULL;
    rwalk_restored = 0;
    rwalk_failures = 0;
    rwalk_stage = "idle";
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("radar walk on X4.exe: the call, the pins' view, tamper, restore PASS");
}
