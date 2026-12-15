
static void test_rwalk_fallback(void *accept, void *stop) {
    /* 'lean' without the class knowledge (another filter): the same vectors and the same questions in
     * the same order */
    rwalk_lean_pinned = 0;
    for (unsigned trial = 0; trial < 100u; trial++) {
        walk_test.seed = 0x51afd7ed558ccdull * (trial + 1u);
        walk_test.made = walk_test.used = 0;
        rwalk_bank_test = (int)(trial & 1u);
        unsigned char *const root = test_rwalk_tree(0, rwalk_bank());
        rwalk_descend how = {stop, (unsigned char)(trial / 2u % 2u)}, *descend = trial % 5u ? &how : NULL;
        rwalk_vector a = {0}, b = {0}, c = {0};
        walk_test.asks = 0;
        walk_test.order = 7;
        for (unsigned k = 0; k < 2; k++) {
            test_rwalk_native(root, &a, accept, descend, 0);
        }
        const unsigned asks = walk_test.asks;
        const uint64_t order = walk_test.order;
        const size_t n = (size_t)(a.end - a.begin);
        rwalk_mode = RWALK_LEAN;
        walk_test.asks = 0;
        walk_test.order = 7;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &b, accept, descend, 0);
        }
        assert(walk_test.asks == asks && walk_test.order == order);
        assert((size_t)(b.end - b.begin) == n && (!n || !memcmp(a.begin, b.begin, n * sizeof(void *))));
        rwalk_mode = RWALK_LEAN_CHECK;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &c, accept, descend, 0);
        }
        assert(rwalk_mode == RWALK_LEAN_CHECK && !rwalk_bad && (size_t)(c.end - c.begin) == n &&
               (!n || !memcmp(a.begin, c.begin, n * sizeof(void *))));
        free(a.begin);
        free(b.begin);
        free(c.begin);
    }
    assert(!rwalk_known_count);
}

static void test_rwalk_known_classes(void) {
    for (unsigned i = 0; i <= RWALK_CONTAIN_SLOT; i++) {
        test_rwalk_vt_yes[i] = test_rwalk_vt_no[i] = test_rwalk_vt_other[i] = (void *)test_rwalk_other_fn;
    }
    test_rwalk_vt_yes[RWALK_CONTAIN_SLOT] = (void *)test_rwalk_yes_fn;
    test_rwalk_vt_no[RWALK_CONTAIN_SLOT] = (void *)test_rwalk_no_fn;
}

/* 'lean' with it: the checker's answer taken from the class where slot 616 is a shared body: the
 * same vectors, the accept filter asked the same in the same order, the checker asked only for
 * the other class (asked + known = X4's asks) */
static uint64_t test_rwalk_known(void *accept, uint64_t *known_out) {
    test_rwalk_known_classes();
    void *contain_vt[4] = {0, 0, 0, (void *)test_rwalk_contain};
    rwalk_ask_test = (const void *)test_rwalk_contain;
    rwalk_yes_test = (const void *)test_rwalk_yes_fn;
    rwalk_no_test = (const void *)test_rwalk_no_fn;
    test_rwalk_classes = 1;
    uint64_t lean_total = 0, known_total = 0;
    for (unsigned trial = 0; trial < 300u; trial++) {
        walk_test.seed = 0x2545f4914f6cdd1dull * (trial + 1u);
        walk_test.made = walk_test.used = 0;
        rwalk_bank_test = (int)(trial & 1u);
        unsigned char *const root = test_rwalk_tree(0, rwalk_bank());
        struct {
            void **vt;
            unsigned char pad[RWALK_CONTAIN_WANT - 8u], want;
        } checker = {contain_vt, {0}, (unsigned char)(trial % 3u)};
        rwalk_descend how = {&checker, 1};
        rwalk_vector a = {0}, b = {0}, c = {0};
        walk_test.asks = 0;
        test_rwalk_contain_asks = 0;
        walk_test.order = 7;
        for (unsigned k = 0; k < 2; k++) {
            test_rwalk_native(root, &a, accept, &how, 0);
        }
        const unsigned asks = walk_test.asks, contain = test_rwalk_contain_asks;
        const uint64_t order = walk_test.order;
        const size_t n = (size_t)(a.end - a.begin);
        const LONG64 known0 = rwalk_known_count, asked0 = rwalk_asked;
        rwalk_mode = RWALK_LEAN;
        walk_test.asks = 0;
        test_rwalk_contain_asks = 0;
        walk_test.order = 7;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &b, accept, &how, 0);
        }
        assert(walk_test.asks == asks &&
               walk_test.order == order);      /* the accept filter: the same questions in the same order */
        assert(test_rwalk_contain_asks == (unsigned)(rwalk_asked - asked0) &&
               (unsigned)(rwalk_asked - asked0 + rwalk_known_count - known0) == contain);
        assert((size_t)(b.end - b.begin) == n && (!n || !memcmp(a.begin, b.begin, n * sizeof(void *))));
        rwalk_mode = RWALK_LEAN_CHECK;
        for (unsigned k = 0; k < 2; k++) {
            rwalk_entry(root, &c, accept, &how, 0);
        }
        assert(rwalk_mode == RWALK_LEAN_CHECK && !rwalk_bad && (size_t)(c.end - c.begin) == n &&
               (!n || !memcmp(a.begin, c.begin, n * sizeof(void *))));
        lean_total += n;
        known_total += (uint64_t)(rwalk_known_count - known0);
        free(a.begin);
        free(b.begin);
        free(c.begin);
    }
    assert(lean_total > 1000u && known_total > 1000u && rwalk_asked > 0);
    *known_out = known_total;
    return lean_total;
}

static void test_rwalk_lean(void *accept, void *stop) {
    const LONG64 before_lean = rwalk_checked;
    test_rwalk_fallback(accept, stop);
    uint64_t known_total = 0;
    const uint64_t lean_total = test_rwalk_known(accept, &known_total);
    assert(rwalk_checked - before_lean == 800 && !rwalk_bad);
    printf("radar lean verify (synthetic) checked=%lld bad=%lld known=%llu objects=%llu\n",
           (long long)(rwalk_checked - before_lean), (long long)rwalk_bad, (unsigned long long)known_total,
           (unsigned long long)lean_total);
    test_rwalk_classes = 0;
    rwalk_ask_test = rwalk_yes_test = rwalk_no_test = NULL;
    rwalk_known_count = rwalk_asked = 0;
}

static void test_rwalk_lean_image(void) {
    assert(rwalk_lean_pins() && rwalk_arm(RWALK_LEAN) && rwalk_mode == RWALK_LEAN &&
           rwalk_lean_pinned);   /* the lean walk's three functions */
    X4P(RWALK_ANSWER_NO)[1] ^= 1;
    assert(!rwalk_lean_pins());
    X4P(RWALK_ANSWER_NO)[1] ^= 1;
    X4P(RWALK_CONTAIN_ASK)[22] ^= 1;
    assert(rwalk_arm(RWALK_LEAN_CHECK) && !rwalk_lean_pinned);
    X4P(RWALK_CONTAIN_ASK)[22] ^= 1;
    assert(rwalk_arm(RWALK_ON) && rwalk_mode == RWALK_ON);
}
