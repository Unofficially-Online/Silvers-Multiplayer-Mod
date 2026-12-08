/* native_gate_engine_event: what ClearOwner's removal does by the controller's "owns the agent" byte, the stub with the
 * controller in rdi, the one repair pass over ships of players 1, 2, 3 and 8, the site, the pinned builds. */
static unsigned test_eev_removals, test_eev_posts;
static void *test_eev_source, *test_eev_posted[8];
static int test_eev_type;
static double test_eev_before, test_eev_due, test_eev_now;
static uint64_t test_eev_events[8][3];
static void test_eev_remove(void *source, int type, double before) {
    ++test_eev_removals;
    test_eev_source = source;
    test_eev_type = type;
    test_eev_before = before;
}
static void *test_eev_alloc(size_t bytes) {
    assert(bytes == 0x18 && test_eev_posts < 8);
    return memset(test_eev_events[test_eev_posts], 0xee, bytes);
}
static void test_eev_post(void *source, void *event, double time, char immediate) {
    const uint64_t *e = event;
    assert(e[0] == (uint64_t)(uintptr_t)(X4P(EEV_EVENT)) && !e[1] && !e[2] && immediate == 1 &&
           test_eev_posts < 8);
    test_eev_posted[test_eev_posts++] = source;
    test_eev_due = time;
}
static int test_eev_time(double *now) {
    *now = test_eev_now;
    return 1;
}
static unsigned char test_eev_is(void *c, int cls) {
    return cls == 0x2e && ((unsigned char *)c)[0xf0];
}
static void *test_eev_below(void *c) {
    void *n;
    memcpy(&n, (unsigned char *)c + 0xf8, 8);
    return n;
}
typedef struct {
    unsigned char ship[0x210], agent[0xf00], node[0x30], controller[0x100], queue[0x30], events[2][0x30];
    void *event[2];
} test_eev_ship;
static void *test_eev_vt[21];
static void test_eev_make(test_eev_ship *s, uint64_t id, unsigned pending, int bound) {
    memset(s, 0, sizeof(*s));
    void *ship = s->ship, *agent = s->agent, *queue = s->queue, *controller = s->controller,
         *vt = test_eev_vt;
    memcpy(s->ship + 8, &id, 8);
    memcpy(s->ship + 0x20, &queue, 8);
    memcpy(s->ship + 0x200, &controller, 8);
    memcpy(s->agent + EEV_AGENT_SHIP, &ship, 8);
    memcpy(s->node + 0x20, &id, 8);
    memcpy(s->node + 0x28, &agent, 8);
    memcpy(s->controller, &vt, 8);
    s->controller[0xf0] = 1;
    if (bound) {
        memcpy(s->controller + 0x28, &ship, 8);
    }
    /* two pending events, another one first; with pending, the second is the engine-parameter refresh */
    s->event[0] = X4P(EEV_EVENT + 0x100);
    s->event[1] = X4P(pending ? EEV_EVENT : EEV_EVENT + 0x200);
    uint64_t count = 2;
    unsigned char *a = s->events[0], *b = s->events[1], *head = s->queue;
    void *ea = &s->event[0], *eb = &s->event[1];
    memcpy(s->queue + 0x28, &count, 8);
    memcpy(s->queue + 0x20, &a, 8);
    memcpy(s->queue + 8, &a, 8);
    memcpy(a, &head, 8);
    memcpy(a + 0x10, &b, 8);
    memcpy(a + 0x28, &ea, 8);
    memcpy(b, &a, 8);
    memcpy(b + 0x28, &eb, 8);
}
static void test_eev_link(test_eev_ship *parent, test_eev_ship *child, unsigned side) {
    unsigned char *p = parent->node, *c = child->node;
    memcpy(p + side, &c, 8);
    memcpy(c, &p, 8);
}
static void test_engine_event(void) {
    const int saved_scope = pstk_scope_slot, saved_installed = eev_installed;
    const char *saved_why = eev_why;
    void *(*const alloc)(size_t) = join_flight_alloc;
    void (*const post)(void *, void *, double, char) = join_evqt_post;
    int (*const time)(double *) = pnat_fn.time;
    static unsigned char controller[0x60];
    int source = 0;
    /* A controller that owns its pathing agent removes the event; one that handed it on leaves it to the new one. */
    eev_remove_test = test_eev_remove;
    eev_kept = eev_removed = 0;
    test_eev_removals = 0;
    controller[EEV_OWNS_AGENT] = 1;
    eev_clear(&source, 0x20f, -1.0, controller);
    assert(test_eev_removals == 1 && test_eev_source == &source && test_eev_type == 0x20f &&
           test_eev_before == -1.0 && eev_removed == 1 && !eev_kept);
    controller[EEV_OWNS_AGENT] = 0;
    eev_clear(&source, 0x20f, -1.0, controller);
    assert(test_eev_removals == 1 && eev_kept == 1);
    eev_clear(&source, 0x20f, -1.0, NULL);
    assert(test_eev_removals == 2 && eev_removed == 2);
    /* The stub as ClearOwner calls it: the controller in rdi. */
    unsigned char *code = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD old;
    assert(code);
    static const unsigned char call[] = {0x57, 0x48, 0x83, 0xec, 0x20, 0x4c, 0x89, 0xcf, 0x45, 0x31,
                                         0xc9, 0x48, 0xb8, 0,    0,    0,    0,    0,    0,    0,
                                         0,    0xff, 0xd0, 0x48, 0x83, 0xc4, 0x20, 0x5f, 0xc3};
    unsigned char *stub = code + 0x100;
    memcpy(code, call, sizeof(call));
    memcpy(code + 13, &stub, 8);
    eev_write_stub(stub);
    assert(VirtualProtect(code, 0x1000, PAGE_EXECUTE_READ, &old));
    void (*run)(void *, int, double, void *) = (void (*)(void *, int, double, void *))(void *)code;
    run(&source, 0x20f, -1.0, controller);
    assert(test_eev_removals == 2 && eev_kept == 2);
    controller[EEV_OWNS_AGENT] = 1;
    run(&source, 0x20f, -1.0, controller);
    assert(test_eev_removals == 3 && eev_removed == 3 && test_eev_type == 0x20f && test_eev_before == -1.0);
    VirtualFree(code, 0, MEM_RELEASE);
    eev_remove_test = NULL;
    /* The repair: player 1's ship has its refresh; those of players 2, 3 and 8 lost it; one ship's controller is another's,
     * one has no controller at all, one node's ship is gone. The tree by ID: 40 <- 20 <- 10; 20 -> 30; 40 -> 60 <- 50; 60 -> 70. */
    static test_eev_ship s[7];
    unsigned char manager[0x200];
    memset(manager, 0, sizeof(manager));
    test_eev_vt[3] = (void *)test_eev_is;
    test_eev_vt[20] = (void *)test_eev_below;
    test_eev_make(&s[0], 10, 1, 1);
    test_eev_make(&s[1], 20, 0, 1);
    test_eev_make(&s[2], 30, 0, 1);
    test_eev_make(&s[3], 40, 0, 0);
    test_eev_make(&s[4], 50, 0, 1);
    test_eev_make(&s[5], 60, 0, 1);
    test_eev_make(&s[6], 70, 0, 1);
    memset(s[5].ship + 0x200, 0, 8);
    memset(s[6].ship + 8, 0xff, 8);
    unsigned char *head = manager + EEV_TREE, *root = s[3].node, *m = manager, *saved_manager;
    memcpy(head + 8, &root, 8);
    memcpy(root, &head, 8);
    test_eev_link(&s[3], &s[1], 8);
    test_eev_link(&s[1], &s[0], 8);
    test_eev_link(&s[1], &s[2], 0x10);
    test_eev_link(&s[3], &s[5], 0x10);
    test_eev_link(&s[5], &s[4], 8);
    test_eev_link(&s[5], &s[6], 0x10);
    /* slot 8's controller below another one */
    static unsigned char upper[0x100];
    void *vt = test_eev_vt, *lower = s[4].controller, *up = upper;
    memcpy(upper, &vt, 8);
    upper[0xf0] = 0;
    memcpy(upper + 0xf8, &lower, 8);
    memcpy(s[4].ship + 0x200, &up, 8);
    memcpy(&saved_manager, X4P(EEV_MANAGER), 8);
    memcpy(X4P(EEV_MANAGER), &m, 8);
    join_flight_alloc = test_eev_alloc;
    join_evqt_post = test_eev_post;
    pnat_fn.time = test_eev_time;
    test_eev_now = 500.0;
    test_eev_posts = 0;
    assert(eev_pending(s[0].ship) == 1 && eev_pending(s[1].ship) == 0 && eev_bound(s[4].ship) &&
           !eev_bound(s[3].ship) && !eev_bound(s[5].ship));
    /* Only installed, only at its tick, never inside a slot's scope. */
    eev_passes = eev_all = eev_us = 0;
    pstk_scope_slot = 0;
    eev_installed = 0;
    eev_pass(100 + EEV_REPAIR_AFTER, 100);
    assert(!test_eev_posts);
    eev_installed = 1;
    eev_pass(100, 100);
    eev_pass(101 + EEV_REPAIR_AFTER, 100);
    pstk_scope_slot = 2;
    eev_pass(100 + EEV_REPAIR_AFTER, 100);
    pstk_scope_slot = 0;
    assert(!test_eev_posts && !eev_passes);
    eev_why = "-";
    eev_pass(100 + EEV_REPAIR_AFTER, 100);
    assert(test_eev_posts == 3 && test_eev_posted[0] == s[1].ship && test_eev_posted[1] == s[2].ship &&
           test_eev_posted[2] == s[4].ship && test_eev_due == 501.0);
    assert(eev_ships == 6 && eev_missing == 3 && eev_posted == 3 &&
           eev_repair_tick == 100 + EEV_REPAIR_AFTER && !strcmp(eev_why, "-"));
    char out[256];
    assert(eev_status(out, sizeof(out)) > 0 && strstr(out, " repair=6/3/3/130 all=1/3 us="));
    assert(!eev_status(out, 8));
    test_eev_posts = 0;
    eev_pass(99 + EEV_REPAIR_AFTER + EEV_PERIOD, 100);
    eev_pass(129, 100);
    assert(!test_eev_posts); /* once every period, each time from scratch */
    eev_pass(100 + EEV_REPAIR_AFTER + EEV_PERIOD, 100);
    assert(test_eev_posts == 3 && eev_passes == 2 && eev_all == 6);
    /* A torn tree ends the walk and says so; no manager likewise; an empty tree is fine. */
    memset(s[2].node, 0, 8);
    test_eev_posts = 0;
    eev_repair(7, 1.0);
    assert(!strcmp(eev_why, "tree") && test_eev_posts == 2);
    memset(head + 8, 0, 8);
    eev_why = "-";
    eev_repair(7, 1.0);
    assert(!eev_ships && !strcmp(eev_why, "-"));
    memset(X4P(EEV_MANAGER), 0, 8);
    eev_repair(7, 1.0);
    assert(!strcmp(eev_why, "manager"));
    memcpy(X4P(EEV_MANAGER), &saved_manager, 8);
    /* No pins on the plain image: refused, nothing written. The site's write, check and restore. */
    eev_installed = 0;
    assert(!eev_install() && !strcmp(eev_why, "pins") && eev_owned());
    unsigned char saved_site[5];
    memcpy(saved_site, X4P(EEV_SITE), 5);
    assert((eev_page = eev_alloc_page()) != NULL);
    eev_write_stub(eev_page);
    static const unsigned char before[5] = {0xe8, 1, 2, 3, 4};
    memcpy(X4P(EEV_SITE), before, 5);
    memcpy(eev_original, before, 5);
    const int32_t rel = (int32_t)((intptr_t)eev_page - (intptr_t)(X4P(EEV_SITE) + 5));
    eev_patched[0] = 0xe8;
    memcpy(eev_patched + 1, &rel, 4);
    assert(view_cas_bytes(EEV_SITE, eev_original, eev_patched, 5));
    eev_installed = 1;
    assert(eev_owned());
    X4P(EEV_SITE)[2] ^= 1;
    assert(!eev_owned());
    eev_restore();
    assert(eev_installed && !strcmp(eev_why, "restore"));
    X4P(EEV_SITE)[2] ^= 1;
    eev_page[2] ^= 1;
    assert(!eev_owned());
    eev_page[2] ^= 1;
    assert(eev_owned());
    eev_restore();
    assert(!eev_installed && !memcmp(X4P(EEV_SITE), before, 5));
    memcpy(X4P(EEV_SITE), saved_site, 5);
    VirtualFree(eev_page, 0, MEM_RELEASE);
    eev_page = NULL;
    join_flight_alloc = alloc;
    join_evqt_post = post;
    pnat_fn.time = time;
    pstk_scope_slot = saved_scope;
    eev_installed = saved_installed;
    eev_why = saved_why;
    eev_kept = eev_removed = 0;
    eev_ships = eev_missing = eev_posted = eev_repair_tick = eev_passes = eev_all = eev_us = 0;
    puts("engine refresh kept at a change of controls, stub, repair and site tests PASS");
}
/* With the pinned image loaded (test_engine_rng_native_image). */
static void test_engine_event_image(void) {
    assert(eev_pins());
    /* ClearOwner: the controller into rdi, type 0x20f, the call, then its own test of the byte the stub reads. */
    assert(!memcmp(X4P(0xea9247), "\x48\x8b\xf9", 3) &&
           !memcmp(X4P(0xea9262), "\xba\x0f\x02\x00\x00\xe8", 6) &&
           !memcmp(X4P(0xea926c), "\x80\x7f\x58\x00", 4));
    assert(X4REL(EEV_SITE + 5u, *(int32_t *)(X4P(EEV_SITE + 1u))) == EEV_REMOVE);
    /* The transfer constructor clears it in the controller it takes over from; the fresh one sets its own. */
    assert(!memcmp(X4P(0xea4d8b), "\xc6\x47\x58\x00", 4) && !memcmp(X4P(0xea4ad1), "\xc6\x46\x58\x01", 4));
    /* The event class answers type 0x20f; the bind's post is the one the repair calls. */
    const uint64_t type = *(uint64_t *)(X4P(EEV_EVENT) + 8) - 0x140000000ULL;
    assert(!memcmp(image + type, "\xb8\x0f\x02\x00\x00\xc3", 6));
    assert(X4P(0xea9105)[0] == 0xe8 && X4REL(0xea910au, *(int32_t *)(X4P(0xea9106))) == EEV_POST);
    X4P(EEV_SITE)[1] ^= 1;
    assert(!eev_pins());
    X4P(EEV_SITE)[1] ^= 1;
    assert(eev_pins());
}
