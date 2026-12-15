/* Stand-ins for the graphics exports called by the mapped setup and shutdown routines. */
static struct {
    unsigned result, sets, stops, releases, queries, late;
} test_sl;
static int test_sl_set(void *info) {
    assert(info);
    ++test_sl.sets;
    return test_sl.result;
}
static int test_sl_shutdown(void) {
    ++test_sl.stops;
    return 0;
}
static int test_sl_release(void *module) {
    assert(module);
    ++test_sl.releases;
    return 1;
}
static int test_sl_query(void *view, void *state, void *options) {
    assert(view && state && options);
    ++test_sl.queries;
    if (test_sl.releases) {
        ++test_sl.late;
    }
    return 0;
}

/* Bind mapped graphics entry points only on the private native test image. */
/* Read pointer slots from the already verified function's RIP-relative operands. */
static void test_sl_bind(unsigned end, void *value) {
    unsigned char *p = X4P(end);
    int32_t d;
    memcpy(&d, p - 4, 4);
    assert(p + d >= image && p + d + 8 <= image + x4_builds[x4_build].image_size);
    memcpy(p + d, &value, 8);
}
static void test_sl_run(unsigned failed, unsigned fixed) {
    static uint64_t helper[8], state[0x220], device[0x370], queues[3][2];
    /* flags [0] on, [1] DLSS-G, [2] DLSS, [3] Reflex, [4] the other Reflex byte (kept by both exits) */
    memset(state, 0, sizeof(state));
    helper[6] = (uintptr_t)state;
    state[0] = 0x0101010101ull;
    state[1] = (uintptr_t)helper;
    queues[0][0] = 1;
    queues[1][0] = 2;
    queues[2][0] = 3;
    test_sl_bind(0xfb1c3au, queues[0]);
    test_sl_bind(0xfb1c41u, queues[1]);
    test_sl_bind(0xfb1c5du, queues[2]);
    test_sl_bind(0xfb1c52u, NULL);
    test_sl_bind(0xfb1c6eu, NULL);
    test_sl_bind(0xfb1c80u, NULL);
    test_sl_bind(0xfb1cedu, device);
    test_sl_bind(0xfb1d7du, (void *)test_sl_set);
    test_sl_bind(0xfafcabu, (void *)test_sl_shutdown);
    test_sl_bind(0xfafccfu, (void *)test_sl_release);
    test_sl_bind(0xfb1ddfu, (void *)test_sl_query);
    test_sl.sets = test_sl.stops = test_sl.releases = test_sl.queries = test_sl.late = 0;
    test_sl.result = failed;
    ((void (*)(void *))X4P(0xfb1c10u))(helper);
    /* unguarded failure: Shutdown clears [0..2] and releases the module, then the late query; guarded: the
     * flags [0..3] cleared, no Shutdown, no release, the query reaches the loaded module */
    const uint64_t flags = state[0] & 0xffffffffffull;
    assert(test_sl.sets == 1 && test_sl.stops == (failed && !fixed) &&
           test_sl.releases == (failed && !fixed));
    assert(flags == (!failed ? 0x0101010101ull : fixed ? 0x0100000000ull : 0x0101000000ull));
    assert(test_sl.queries == 1 && test_sl.late == (failed && !fixed));
}

static unsigned char *test_sl_silence_logger(void) {
    unsigned char *site = X4P(SL_SETUP_SITE), *logger = X4P(0x14b9a30u);
    /* Silence only the test image's logger, which needs a live game. */
    assert(x4_rel_target(0xfb1d97u, 0xfb1d93u) == 0x14b9a30u);
    *logger = 0xc3;
    FlushInstructionCache(GetCurrentProcess(), logger, 1);

    return site;
}
static void test_sl_check_sites(unsigned char *site, unsigned first) {
    unsigned char *other[] = {site,           site + 1,       site + 7,       X4P(0xfb1c64u), X4P(0xfb1d7fu),
                              X4P(0xfb1cc3u), X4P(0xfb1cc8u), X4P(0xfb1e37u), X4P(0xfb1e57u), X4P(0xfafccfu)};
    for (unsigned i = first; i < sizeof(other) / sizeof(*other); i++) {
        *other[i] ^= 1;
        assert(!sl_setup_arm() && !sl_setup_installed);
        *other[i] ^= 1;
    }
}
static void test_sl_rebuild_site(void) {
    assert(sl_rebuild_pins());
    {
        unsigned char *w = X4P(SL_PRESENT_LOST_OR);
        w[6] ^= 1;
        assert(!sl_rebuild_pins());
        w[6] ^= 1;
        assert(sl_rebuild_pins());
    }
}
