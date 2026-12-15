/* The construction map's own UI events (presentation/ui/replay/ui_plan_events.h) on fake
 * objects: the editing client's post becomes an event of the slot and the native event is
 * freed; every refusal drops it there (no events family, outside the local phase, another
 * slot, another source, a value of another kind); the section rule; the apply builds the same
 * event (screen, control, the macro's box) and posts it on the universe's player at the game
 * time; a macro this build does not know is stale. Native image: the four sites inside their
 * pins, the pins, installed and taken back on a copy. */
static unsigned char tpev_player[0x40], tpev_other[0x40], tpev_macro[0x60], tpev_built[UIPEV_EVENT_SIZE];
static void *tpev_vtable[2];
static unsigned tpev_freed;
static void *tpev_destroy(void *event, unsigned flags) {
    assert(flags == 1);
    ++tpev_freed;
    memset(event, 0, UIPEV_EVENT_SIZE);
    return event;
}
typedef struct {
    void *source, *event;
    double time;
} tpev_call;
static tpev_call tpev_posts[4];
static unsigned tpev_n;
static void tpev_post(void *source, void *event, double time) {
    assert(tpev_n < 4);
    tpev_posts[tpev_n++] = (tpev_call){source, event, time};
}
static void *tpev_alloc(size_t size, uintptr_t a, uintptr_t b, uintptr_t c, unsigned align) {
    (void)a;
    (void)b;
    (void)c;
    assert(size == UIPEV_EVENT_SIZE && align == 0x10);
    return tpev_built;
}
/* An MSVC std::string of the test: its text always on the heap (capacity 63). */
static void tpev_string(unsigned char *s, const char *text, size_t n) {
    char *heap = calloc(64, 1);
    const uint64_t capacity = 63, size = n;
    assert(heap && n < 64);
    memcpy(heap, text, n);
    memcpy(s, &heap, 8);
    memcpy(s + 0x10, &size, 8);
    memcpy(s + 0x18, &capacity, 8);
}
static void *tpev_assign(void *s, const char *text, size_t n) {
    uint64_t capacity = 0;
    memcpy(&capacity, (unsigned char *)s + 0x18, 8);
    assert(capacity == 0xf);   /* the empty state X4 leaves before assign */
    tpev_string(s, text, n);
    return s;
}
static void *tpev_box(void *out, void *value) {
    void *box = calloc(16, 1);
    assert(box);
    memcpy(box, value, 16);
    memcpy(out, &box, 8);
    return out;
}
static void *tpev_source(void) {
    return tpev_player;
}
static void *tpev_macro_find(const char *name, unsigned n) {
    return n == 31 && !memcmp(name, "dockarea_arg_m_station_01_macro", 31) ? tpev_macro : NULL;
}
static int tpev_now(double *now) {
    *now = 862.5;
    return 1;
}
/* The event as X4's construction map makes it: the vtable, screen, control, the macro's box
 * (or none). */
static void tpev_event(unsigned char *event, const char *screen, const char *control, void *macro,
                       uint32_t type) {
    memset(event, 0, UIPEV_EVENT_SIZE);
    void *vt = tpev_vtable;
    memcpy(event, &vt, 8);
    tpev_string(event + UIPEV_SCREEN, screen, strlen(screen));
    tpev_string(event + UIPEV_CONTROL, control, strlen(control));
    if (macro) {
        unsigned char *box = calloc(16, 1);
        assert(box);
        memcpy(box, &type, 4);
        memcpy(box + 8, &macro, 8);
        memcpy(event + UIPEV_VALUE, &box, 8);
    }
}
static void tpev_setup(void) {
    tpev_vtable[0] = (void *)tpev_destroy;
    tpev_vtable[1] = NULL;
    tpev_string(tpev_macro + UIPEV_MACRO_NAME, "dockarea_arg_m_station_01_macro", 31);
    uipev_source_test = tpev_source;
    uipev_macro_test = tpev_macro_find;
    uipev_fn.post = tpev_post;
    uipev_fn.alloc = tpev_alloc;
    uipev_fn.assign = tpev_assign;
    uipev_fn.box = tpev_box;
    uipev_fn.now = tpev_now;
    uipev.seen = uipev.sent = uipev.dropped = uipev.applied = uipev.stale = 0;
    tpev_freed = 0;
    tpev_n = 0;
    ui_thread = GetCurrentThreadId();
    uirep_ui_depth = 1;
    uirep_replaying = 0;
    uirep_stopped = 0;
    pstk_capturing = 1;
    uirep_armed = 1;
    pstk_capture_slot = 1;
    uirep_families = UIREP_FAMILY_EVENTS;
    uirep_queue_head = 0;
    uirep_queue_count = 0;
    pstk_capture_start = 10;
    stats.issued = 51851;
    pilot_stop = 60000;
    mpp_armed = 0;
    uipev.events_on = 1;
    uipev.apply_ready = 1;
}

static void tpev_capture(void) {
    unsigned char event[UIPEV_EVENT_SIZE];
    /* the dock module put into the plan: an event of slot 1, the native one freed and never
     * posted */
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, UIPEV_TYPE_MACRO);
    uipev_p0(tpev_player, event, 862.5);
    assert(uipev.seen == 1 && uipev.sent == 1 && !uipev.dropped && tpev_freed == 1 && !tpev_n &&
           uirep_queue_count == 1);
    const uirep_event *e = &uirep_queue[0];
    const char *why = "-";
    assert(e->op == UIPEV_OP && e->length == 1 + 34 + 1 + 0 + 1 + 1 + 31 && e->data[0] == 34 &&
           !memcmp(e->data + 1, "AddFloatingItemsToConstructionPlan", 34));
    assert(e->data[35] == 0 && e->data[36] == 1 && e->data[37] == 31 &&
           !memcmp(e->data + 38, "dockarea_arg_m_station_01_macro", 31));
    assert(uipev_event_ok(1, e->data, e->length, &why) &&
           uirep_event_ok(1, UIPEV_OP, e->data, e->length, &why));
    /* the section rule: another slot without personal missions, no events family, a length off,
     * an empty screen, kind 1 without a name */
    assert(!uipev_event_ok(2, e->data, e->length, &why) && !strcmp(why, "ui_plan_event"));
    mpp_armed = 1;
    assert(uipev_event_ok(2, e->data, e->length, &why));
    mpp_armed = 0;
    uirep_families = 0;
    assert(!uipev_event_ok(1, e->data, e->length, &why));
    uirep_families = UIREP_FAMILY_EVENTS;
    assert(!uipev_event_ok(1, e->data, e->length - 1u, &why) &&
           !uipev_event_ok(1, e->data, e->length + 1u, &why));
    {
        unsigned char bad[8] = {0, 0, 0, 0};
        assert(!uipev_event_ok(1, bad, 4, &why));
        const unsigned char named[] = {1, 'A', 0, 1, 0};
        assert(!uipev_event_ok(1, named, 5, &why));
        const unsigned char none[] = {1, 'A', 0, 0, 0};
        assert(uipev_event_ok(1, none, 5, &why));
    }
}

static void tpev_apply(void) {
    const uirep_event *e = &uirep_queue[0];
    const char *why = "-";
    /* the apply, on every client: the same event built and posted on the universe's player at the
     * game time */
    assert(uipev_run(1, e->data, &why) && uipev.applied == 1 && tpev_n == 1 &&
           tpev_posts[0].source == tpev_player && tpev_posts[0].event == tpev_built &&
           tpev_posts[0].time == 862.5);
    {
        void *vt = NULL;
        memcpy(&vt, tpev_built, 8);
        assert(vt == (void *)(X4P(UIPEV_VTABLE)));
        char text[UIPEV_TEXT_MAX + 1];
        unsigned n = 0;
        assert(uipev_text(tpev_built + UIPEV_SCREEN, text, UIPEV_TEXT_MAX, &n) && n == 34 &&
               !strcmp(text, "AddFloatingItemsToConstructionPlan"));
        assert(uipev_text(tpev_built + UIPEV_CONTROL, text, UIPEV_TEXT_MAX, &n) && !n);
        unsigned char *box = NULL;
        uint32_t type = 0;
        void *m = NULL;
        memcpy(&box, tpev_built + UIPEV_VALUE, 8);
        assert(box);
        memcpy(&type, box, 4);
        memcpy(&m, box + 8, 8);
        assert(type == UIPEV_TYPE_MACRO && m == tpev_macro);
        /* what the capture reads of it is what was sent */
        unsigned char again[UIREP_EVENT_FIT];
        unsigned k = 0;
        assert(uipev_read(tpev_built, again, &k, &why) && k == e->length && !memcmp(again, e->data, k));
    }
    /* a removal without a value; a macro this build does not know: stale on every client, nothing
     * posted */
    {
        const unsigned char none[] = {31,  'R', 'e', 'm', 'o', 'v', 'e', 'M', 'a', 'c', 'r', 'o',
                                      'F', 'r', 'o', 'm', 'C', 'o', 'n', 's', 't', 'r', 'u', 'c',
                                      't', 'i', 'o', 'n', 'P', 'l', 'a', 'n', 0,   0,   0};
        assert(uipev_run(1, none, &why) && tpev_n == 2);
        unsigned char *box = (unsigned char *)1;
        memcpy(&box, tpev_built + UIPEV_VALUE, 8);
        assert(!box);
    }
    {
        unsigned char unknown[80];
        memcpy(unknown, e->data, e->length);
        unknown[38] = 'X';
        assert(uipev_run(1, unknown, &why) && tpev_n == 2 && uipev.stale == 1);
    }
}

static void tpev_refusals(void) {
    unsigned char event[UIPEV_EVENT_SIZE];
    /* refusals: dropped where it was made, never sent, never posted */
    const LONG64 dropped = uipev.dropped;
    unsigned freed = tpev_freed;
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, UIPEV_TYPE_MACRO);
    uipev.events_on = 0;
    uipev_p0(tpev_player, event, 1.0);
    assert(uipev.dropped == dropped + 1 && !strcmp(uipev.last, "no_events") && tpev_freed == ++freed);
    uipev.events_on = 1;
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, UIPEV_TYPE_MACRO);
    uirep_ui_depth = 0;
    uipev_p1(tpev_player, event, 1.0);
    assert(uipev.dropped == dropped + 2 && !strcmp(uipev.last, "not_local"));
    uirep_ui_depth = 1;
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, UIPEV_TYPE_MACRO);
    pstk_capture_slot = 3;
    uipev_p2(tpev_player, event, 1.0);
    assert(uipev.dropped == dropped + 3 && !strcmp(uipev.last, "slot"));
    pstk_capture_slot = 1;
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, UIPEV_TYPE_MACRO);
    uipev_p3(tpev_other, event, 1.0);
    assert(uipev.dropped == dropped + 4 && !strcmp(uipev.last, "source"));
    tpev_event(event, "AddFloatingItemsToConstructionPlan", "", tpev_macro, 0x54u);
    uipev_p0(tpev_player, event, 1.0);
    assert(uipev.dropped == dropped + 5 && !strcmp(uipev.last, "value_kind"));
    assert(tpev_freed == freed + 4 && uipev.sent == 1 && uirep_queue_count == 1 && tpev_n == 2 &&
           uipev.seen == 6);
    {
        char out[160];
        assert(uipev_status(out, sizeof(out)) > 0 && strstr(out, " plan_events=0/6/1/5/2/1 last=value_kind"));
    }
}

static void test_ui_plan_events(void) {
    const DWORD thread = ui_thread;
    const int depth = uirep_ui_depth, replaying = uirep_replaying, stopped = uirep_stopped,
              capturing = pstk_capturing, armed = uirep_armed;
    const unsigned slot = pstk_capture_slot, families = uirep_families, head = uirep_queue_head,
                   count = uirep_queue_count;
    const uint64_t start = pstk_capture_start, stop = pilot_stop, issued = stats.issued;
    const int mpp = mpp_armed;
    tpev_setup();
    tpev_capture();
    tpev_apply();
    tpev_refusals();
    uipev_source_test = NULL;
    uipev_macro_test = NULL;
    memset(&uipev_fn, 0, sizeof(uipev_fn));
    uipev.seen = uipev.sent = uipev.dropped = uipev.applied = uipev.stale = 0;
    uipev.last = "-";
    uipev.events_on = 0;
    uipev.apply_ready = 0;
    ui_thread = thread;
    uirep_ui_depth = depth;
    uirep_replaying = replaying;
    uirep_stopped = stopped;
    pstk_capturing = capturing;
    uirep_armed = armed;
    pstk_capture_slot = slot;
    uirep_families = families;
    uirep_queue_head = head;
    uirep_queue_count = count;
    pstk_capture_start = start;
    pilot_stop = stop;
    stats.issued = issued;
    mpp_armed = mpp;
    puts("Construction map event capture, apply, removals, stale macros and refusals PASS");
}

static void tpev_sites(void) {
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        assert(hash_ok(X4P(uipev_sites[i].pin), uipev_sites[i].pin_size,
                       uipev_sites[i].sha)); /* X4's bytes through the view */
    }
    assert(uipev_overlaps(X4P(uipev_sites[1].rva), 1) && !uipev_overlaps(X4P(0x1000u), 16));
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        const unsigned r = uipev_sites[i].rva;
        int32_t rel;
        memcpy(&rel, X4P(r) + 1, 4);
        assert(X4P(r)[0] == 0xe8 && X4P(r) + 5 + rel == uipev.page + UIPEV_STUB * i);
        void *to = NULL;
        memcpy(&to, uipev.page + UIPEV_STUB * i + 6, 8);
        assert(to == uipev_targets[i]);
    }
}

/* The pinned image: each site a call of the post inside its pin, after the vtable store;
 * installed and taken back on a copy. */
static void test_ui_plan_events_native_image(const char *path) {
    unsigned char *const prior = image;
    const int armed = uirep_armed;
    const unsigned families = uirep_families;
    image = test_pmath_map(path);
    uipev.pins_checked = 0;
    assert(uipev_pins());
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        const uipev_site *const s = &uipev_sites[i];
        int32_t rel;
        memcpy(&rel, X4P(s->rva) + 1, 4);
        assert(X4P(s->rva)[0] == 0xe8 && X4REL(s->rva + 5u, rel) == UIPEV_POST &&
               s->rva + 5u == s->pin + s->pin_size);
        memcpy(&rel, X4P(s->pin) + 3, 4);
        assert(X4P(s->pin)[1] == 0x8d && X4REL(s->pin + 7u, rel) == UIPEV_VTABLE); /* lea rax, the vtable */
    }
    unsigned char before[UIPEV_SITES][5];
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        memcpy(before[i], X4P(uipev_sites[i].rva), 5);
    }
    uirep_armed = 1;
    uirep_families = UIREP_FAMILY_EVENTS;
    uipev.installed = 0;
    uipev.page = NULL;
    assert(uipev_state() == 0 && uipev_arm(1) && uipev.installed && uipev.events_on && uipev_state() == 1 &&
           uipev_stubs_intact());
    tpev_sites();
    assert(uipev_arm(0) && !uipev.events_on); /* armed already: only the family's flag */
    uipev_restore();
    assert(!uipev.installed && uipev_state() == 0);
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        assert(!memcmp(before[i], X4P(uipev_sites[i].rva), 5));
    }
    X4P(uipev_sites[2].pin + 0x10u)[0] ^= 1;
    uipev.pins_checked = 0;
    assert(!uipev_arm(1) && !strcmp(uipev.stage, "pins") && !uipev.installed); /* another build */
    X4P(uipev_sites[2].pin + 0x10u)[0] ^= 1;
    uipev.pins_checked = 0;
    uirep_armed = 0;
    assert(!uipev_arm(1) && !strcmp(uipev.stage, "replay"));
    VirtualFree(uipev.page, 0, MEM_RELEASE);
    uipev.page = NULL;
    uipev.stage = "off";
    uipev.apply_ready = 0;
    memset(&uipev_fn, 0, sizeof(uipev_fn));
    uirep_armed = armed;
    uirep_families = families;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    printf("Construction map post sites (%u), pin view, stubs and restore PASS\n", (unsigned)UIPEV_SITES);
}
