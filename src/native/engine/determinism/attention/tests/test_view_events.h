/* determinism/attention/view_events.h: what the four view-switch calls of PostEvent become (synthetic: a fake image base the four vtables
 * are compared against; the sites, the pins and the destructor are checked live). The same for every slot: the module has no slot. */
static unsigned test_vev_posts, test_vev_dtors;
static void *test_vev_last;
static unsigned test_vev_flags;
static uintptr_t test_vev_post(unsigned char *source, unsigned char *event, double time,
                               unsigned char immediate) {
    (void)source;
    (void)time;
    (void)immediate;
    ++test_vev_posts;
    test_vev_last = event;
    return 5;
}
static void *test_vev_dtor(void *event, unsigned flags) {
    ++test_vev_dtors;
    test_vev_last = event;
    test_vev_flags = flags;
    return event;
}
static void test_view_events(void) {
    unsigned char *const fake = (unsigned char *)(uintptr_t)0x7e0000000000ull; /* compared only, never read */
    uintptr_t events[VEV_KINDS + 1];
    unsigned char *const saved_base = vev_base;
    const vev_post_fn saved_post = vev_native_post;
    const vev_dtor_fn saved_dtor = vev_native_dtor;
    const LONG was = vev_on;
    vev_base = fake;
    vev_native_post = test_vev_post;
    vev_native_dtor = test_vev_dtor;
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        events[i] = (uintptr_t)(fake + vev_sites[i].vtable);
    }
    events[VEV_KINDS] = (uintptr_t)(fake + 0x2baf000u); /* another event's vtable */
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        vev_dropped[i] = 0;
    }
    vev_passed = 0;
    test_vev_posts = test_vev_dtors = 0;
    /* Off: every event goes to X4's PostEvent. */
    InterlockedExchange(&vev_on, 0);
    for (unsigned i = 0; i <= VEV_KINDS; i++) {
        assert(vev_post(NULL, (unsigned char *)&events[i], 1.0, 1) == 5);
    }
    assert(test_vev_posts == VEV_KINDS + 1 && !test_vev_dtors && vev_passed == VEV_KINDS + 1);
    /* On: each of the four is released with flag 1 (as PostEvent releases a dispatched event) and not posted; another
     * event, a null one and an unreadable one pass. The module reads no slot: slots 2, 3 and 8 are treated alike. */
    InterlockedExchange(&vev_on, 1);
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        assert(vev_post(NULL, (unsigned char *)&events[i], 1.0, 1) == 0 && test_vev_last == &events[i] &&
               test_vev_flags == 1 && vev_dropped[i] == 1);
    }
    assert(test_vev_dtors == VEV_KINDS && test_vev_posts == VEV_KINDS + 1);
    assert(vev_post(NULL, (unsigned char *)&events[VEV_KINDS], 1.0, 1) == 5 &&
           test_vev_posts == VEV_KINDS + 2);
    assert(vev_post(NULL, NULL, 1.0, 1) == 5 && test_vev_posts == VEV_KINDS + 3 &&
           vev_passed == VEV_KINDS + 3);
    {
        const uint64_t issued = stats.issued;
        const unsigned scope = pstk_scope_slot;
        static const unsigned slots[3] = {2, 3, 8};
        for (unsigned s = 0; s < 3; s++) {
            pstk_scope_slot = slots[s];
            assert(vev_post(NULL, (unsigned char *)&events[1], 1.0, 1) == 0);
        }
        assert(vev_dropped[1] == 4);
        pstk_scope_slot = scope;
        /* Arming is refused once ticks were issued. */
        const int installed = vev_installed;
        vev_installed = 0;
        stats.issued = 5;
        assert(!vev_arm());
        stats.issued = issued;
        vev_installed = installed;
    }
    {
        char row[192];
        assert(vev_status(row, sizeof(row)) && strstr(row, " on=1 dropped=1/4/1/1 passed=7 "));
    }
    vev_base = saved_base;
    vev_native_post = saved_post;
    vev_native_dtor = saved_dtor;
    InterlockedExchange(&vev_on, was);
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        vev_dropped[i] = 0;
    }
    vev_passed = 0;
    puts("view events: off passes every event; on releases the four view events (flag 1) unposted, whatever the slot "
         "(2, 3, 8), and passes any other PASS");
}
/* The live pins on X4 9.00's own image (x4-re/bin/X4.exe, mapped and relocated): PostEvent, each site's window and
 * call, and the four vtables' slot 0 (the destructor the wrapper calls). Arming is not exercised here (it needs the
 * slots' near page and the UI thread of a session). */
static unsigned char *test_pmath_map(const char *path); /* determinism/float/tests/test_portable_math.h */
static void test_view_events_native_image(const char *path) {
    unsigned char *const m = test_pmath_map(path);
    assert(hash_ok(X4B(m, VEV_POST), VEV_POST_SIZE, VEV_POST_SHA));
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        int32_t rel;
        uintptr_t slot0;
        assert(hash_ok(X4B(m, vev_sites[i].site) - VEV_PIN_BEFORE, VEV_PIN_SIZE, vev_sites[i].sha));
        assert(X4B(m, vev_sites[i].site)[0] == 0xe8);
        memcpy(&rel, X4B(m, vev_sites[i].site) + 1, 4);
        assert(X4REL(vev_sites[i].site + 5u, rel) == VEV_POST);
        memcpy(&slot0, X4B(m, vev_sites[i].vtable), 8);
        assert(slot0 == (uintptr_t)(X4B(m, VEV_DTOR)));
    }
    VirtualFree(m, 0, MEM_RELEASE);
    puts("view events native image: PostEvent, the four sites' windows and calls, the four vtables' destructor PASS");
}
