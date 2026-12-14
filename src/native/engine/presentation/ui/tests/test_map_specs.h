/* presentation/ui/map_specs.h: which AddCacheSpecification calls reach X4's function (synthetic: the scope and X4's function are
 * substituted; the entry, its pin and the hook are checked against the image below and live). */
static unsigned test_mspec_added, test_mspec_scope;
static uint32_t test_mspec_kind, test_mspec_flags, test_mspec_trunc;
static double test_mspec_interval;
static void *test_mspec_component;
static void test_mspec_original(void *component, uint32_t kind, const uint32_t *flags, uint32_t truncation,
                                double interval) {
    ++test_mspec_added;
    test_mspec_component = component;
    test_mspec_kind = kind;
    test_mspec_flags = flags ? *flags : 0u;
    test_mspec_trunc = truncation;
    test_mspec_interval = interval;
}
static unsigned test_mspec_scope_of(void) {
    return test_mspec_scope;
}
static unsigned char
        test_mfresh_objects[80]
                           [16]; /* [i]: runtime ID 0x100+i; 0 a highway, 1 a docking bay, the rest sectors */
static unsigned test_mspec_class_of(const void *c) {
    const size_t i = (size_t)((const unsigned char *)c - test_mfresh_objects[0]) / 16u;
    return i >= 80 || i == 1 ? 0u : i == 0 ? MSPEC_CLASS_HIGHWAY : MSPEC_CLASS_SECTOR;
}
static unsigned char *test_mfresh_find(uint64_t id) {
    return id >= 0x100 && id < 0x150 ? test_mfresh_objects[id - 0x100] : NULL;
}
static uint64_t test_mfresh_key(uint64_t id) {
    return id == 0x103 ? 0 : id;
} /* 0x103: made on this client alone */
static void test_map_specs(void) {
    const mspec_fn saved_original = mspec_original_test;
    unsigned (*const saved_scope)(void) = mspec_scope_test;
    const int saved_mode = mspec_mode;
    mspec_original_test = test_mspec_original;
    mspec_scope_test = test_mspec_scope_of;
    mspec_class_test = test_mspec_class_of;
    mspec_calls = mspec_views = mspec_local = mspec_refused = 0;
    for (unsigned i = 0; i < VIEW_UI_SCOPES; i++) {
        mspec_scope[i] = 0;
    }
    unsigned char component[16];
    const uint32_t nine = 9, two = 2;
    test_mspec_added = 0;
    /* Off: every call is X4's, with its arguments as given. */
    mspec_mode = MSPEC_OFF;
    test_mspec_scope = VIEW_UI_RENDER;
    mspec_add(component, 8, &nine, 0x49, -1.0);
    assert(test_mspec_added == 1 && test_mspec_component == component && test_mspec_kind == 8 &&
           test_mspec_flags == 9 && test_mspec_trunc == 0x49 && test_mspec_interval == -1.0 &&
           mspec_calls == 1 && !mspec_views && !mspec_local);
    /* Block: the simulation's own calls (scope none) pass, a map's or radar's kind 8 in any client-local scope is not added. */
    mspec_mode = MSPEC_BLOCK;
    test_mspec_scope = VIEW_UI_NONE;
    mspec_add(component, 8, &two, 0x28, -1.0);
    assert(test_mspec_added == 2 && test_mspec_trunc == 0x28 && mspec_views == 1);
    static const unsigned locals[6] = {VIEW_UI_PRESENT, VIEW_UI_VIEW,  VIEW_UI_DISPATCH,
                                       VIEW_UI_RENDER,  VIEW_UI_SLOT6, VIEW_UI_CAMERA};
    for (unsigned i = 0; i < 6; i++) {
        test_mspec_scope = locals[i];
        mspec_add(component, 8, &nine, 0x49, -1.0);
    }
    assert(test_mspec_added == 2 && mspec_views == 7 && mspec_local == 6 && mspec_refused == 6);
    for (unsigned i = 0; i < 6; i++) {
        assert(mspec_scope[locals[i]] == 1);
    }
    /* Another kind passes at once, whatever the scope (the simulation's kind 2 and 7, a UI-made local component's 7). */
    test_mspec_scope = VIEW_UI_SLOT6;
    mspec_add(component, 7, &nine, 0x6d, 0.0);
    assert(test_mspec_added == 3 && test_mspec_kind == 7);
    mspec_add(component, 2, &nine, 0x6d, 0.0);
    assert(test_mspec_added == 4 && test_mspec_kind == 2 && mspec_views == 7 && mspec_refused == 6);
    /* An out-of-range scope is treated as the simulation's. */
    test_mspec_scope = VIEW_UI_SCOPES;
    mspec_add(component, 8, &nine, 0x49, -1.0);
    assert(test_mspec_added == 5);
    /* Observe: counted as local, and X4's function runs. */
    mspec_mode = MSPEC_OBSERVE;
    test_mspec_scope = VIEW_UI_RENDER;
    mspec_add(component, 8, &two, 0x28, -1.0);
    assert(test_mspec_added == 6 && test_mspec_flags == 2 && test_mspec_trunc == 0x28 && mspec_local == 7 &&
           mspec_refused == 6);
    {
        char row[320];
        mspec_mode = MSPEC_BLOCK;
        assert(mspec_status(row, sizeof(row)) &&
               strstr(row, " mode=block calls=12 views=9 local=7 refused=6 scopes=1/1/1/2/1/1 "));
    }
    /* Arming refuses an unknown mode and a late call. */
    {
        const int installed = mspec_installed;
        mspec_installed = 0;
        assert(!mspec_arm(3));
        const uint64_t issued = stats.issued;
        stats.issued = 5;
        assert(!mspec_arm(MSPEC_BLOCK));
        stats.issued = issued;
        mspec_installed = installed;
    }
    /* presentation/ui/map_fresh.h: what a refused call leaves for the input: sectors and highways asked for with the map's own
     * arguments in the last MFRESH_HISTORY ticks, with an identity every client has; then the refresh itself. */
    {
        const uint64_t issued = stats.issued;
        char text[1024];
        const uint32_t map = MSPEC_MAP_FLAGS, children = 2;
        for (unsigned i = 0; i < 80; i++) {
            const uint64_t id = 0x100u + i;
            memcpy(test_mfresh_objects[i] + 8, &id, 8);
        }
        memset(mspec_wants, 0, sizeof(mspec_wants));
        mspec_asked_sector = mspec_asked_highway = mspec_asked_other = mspec_wants_full = 0;
        mfresh_object_test = test_mfresh_find;
        mfresh_key_test = test_mfresh_key;
        mspec_mode = MSPEC_BLOCK;
        test_mspec_scope = VIEW_UI_PRESENT;
        stats.issued = 1000;
        test_mspec_added = 0;
        mspec_add(test_mfresh_objects[2], 8, &map, 0x49, -1.0);
        mspec_add(test_mfresh_objects[2], 8, &map, 0x49, -1.0); /* twice: one place */
        mspec_add(test_mfresh_objects[0], 8, &map, 0x49, -1.0);
        mspec_add(test_mfresh_objects[1], 8, &map, 0x49, -1.0); /* a highway, a bay */
        mspec_add(test_mfresh_objects[4], 8, &children, 0x28, -1.0);
        mspec_add(test_mfresh_objects[3], 8, &map, 0x49, -1.0);
        assert(!test_mspec_added && mspec_asked_sector == 3 && mspec_asked_highway == 1 &&
               mspec_asked_other == 2);
        assert(mfresh_wants(text, sizeof(text)) && !strcmp(text, "0000000102,0000000100"));
        stats.issued = 1000 + MFRESH_HISTORY;
        assert(mfresh_wants(text, sizeof(text)) && !strcmp(text, "0000000102,0000000100"));
        mspec_add(test_mfresh_objects[2], 8, &map, 0x49, -1.0);
        stats.issued++;
        assert(mfresh_wants(text, sizeof(text)) && !strcmp(text, "0000000102"));
        /* Every place recent: one more is not taken; a stale one makes room. */
        memset(mspec_wants, 0, sizeof(mspec_wants));
        for (unsigned i = 4; i < 4 + MSPEC_WANTS; i++) {
            mspec_add(test_mfresh_objects[i], 8, &map, 0x49, -1.0);
        }
        mspec_add(test_mfresh_objects[2], 8, &map, 0x49, -1.0);
        assert(mspec_wants_full == 1);
        stats.issued += 31;
        mspec_add(test_mfresh_objects[2], 8, &map, 0x49, -1.0);
        assert(mspec_wants_full == 1 && mfresh_wants(text, sizeof(text)) && !strcmp(text, "0000000102"));
        /* The refresh: the map's own arguments, past the block; nothing for an unknown ID or another class. */
        mfresh_added = mfresh_missing = 0;
        assert(mfresh_add(0x102) && test_mspec_added == 1 && test_mspec_component == test_mfresh_objects[2] &&
               test_mspec_kind == 8 && test_mspec_flags == 9 && test_mspec_trunc == 0x49 &&
               test_mspec_interval == -1.0);
        assert(mfresh_add(0x100) && !mfresh_add(0x101) && !mfresh_add(0x999) && !mfresh_add(0) &&
               test_mspec_added == 2);
        assert(mfresh_added == 2 && mfresh_missing == 3 && mfresh_status(text, sizeof(text)) &&
               strstr(text, "added=2 missing=3 faults=0 "));
        mfresh_added = mfresh_missing = 0;
        mspec_asked_sector = mspec_asked_highway = mspec_asked_other = mspec_wants_full = 0;
        mfresh_object_test = NULL;
        mfresh_key_test = NULL;
        memset(mspec_wants, 0, sizeof(mspec_wants));
        stats.issued = issued;
        puts("map fresh: the sectors and highways of refused map calls are kept for a second, once each; the refresh runs "
             "X4's function with the map's arguments for a sector or highway every client has, nothing else PASS");
    }
    mspec_original_test = saved_original;
    mspec_scope_test = saved_scope;
    mspec_class_test = NULL;
    mspec_mode = saved_mode;
    mspec_calls = mspec_views = mspec_local = mspec_refused = 0;
    for (unsigned i = 0; i < VIEW_UI_SCOPES; i++) {
        mspec_scope[i] = 0;
    }
    puts("map specs: off and the simulation's calls reach X4's function with their arguments; block refuses a kind 8 "
         "call in every client-local scope (present, view, dispatch, render, ui, camera) and counts it by scope, another "
         "kind passes at once; observe counts and passes; arming refuses another mode and a late call PASS");
}
/* The live pin on X4 9.00's own image (mapped and relocated): AddCacheSpecification's bytes, its first instruction (the
 * trampoline's copy) and the map behaviours' calls into it with kind 8 (0xdcaaf2, 0xdcab26, 0xdc99da). */
static unsigned char *test_pmath_map(const char *path); /* determinism/float/tests/test_portable_math.h */
static void test_map_specs_native_image(const char *path) {
    unsigned char *const m = test_pmath_map(path);
    assert(hash_ok(X4B(m, MSPEC_FN), MSPEC_SIZE, MSPEC_SHA) &&
           !memcmp(X4B(m, MSPEC_FN), mspec_head, sizeof(mspec_head)));
    static const uint32_t sites[4] = {0xdcaaf2u, 0xdcab26u, 0xdc99dau,
                                      0xdc8d5du}; /* a docked ship's two, a highway's, a sector's */
    for (unsigned i = 0; i < 4; i++) {
        int32_t rel;
        assert(X4B(m, sites[i])[0] == 0xe8);
        memcpy(&rel, X4B(m, sites[i]) + 1, 4);
        assert(X4REL(sites[i] + 5u, rel) == MSPEC_FN);
        /* lea edx,[r9-0x41]: kind 8 with truncation class 0x49 (r9d), or [r9-0x20] with 0x28 */
        int lea = 0;
        for (unsigned back = 4; back <= 8 && !lea; back++) {
            const unsigned char *p = X4B(m, sites[i]) - back;
            lea = p[0] == 0x41 && p[1] == 0x8d && p[2] == 0x51 && (p[3] == 0xbf || p[3] == 0xe0);
        }
        assert(lea);
    }
    VirtualFree(m, 0, MEM_RELEASE);
    puts("map specs native image: AddCacheSpecification's pin and first instruction, the map behaviours' four kind 8 calls PASS");
}
