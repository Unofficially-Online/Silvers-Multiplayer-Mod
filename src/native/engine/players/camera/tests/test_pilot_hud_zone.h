/* The HUD's zone scanners on a client of slot 2..N (players/camera/pilot_hud_zone.h): in the presentation scope a scanner that
 * holds another zone than the one X4's walk finds from X4's player (its parent the slot's room there) is rescanned by its
 * own slot 570 with the manager's player; a started scanner only, no other source, not outside the scope, not with
 * another player in the manager; X4's own rescan to slot 1's zone outside the scope is put right at the next pass; slots
 * 2, 3 and 8 alike. The image test reads what the module relies on. */
#define TPHZ_CLASS 0x200u /* a test component: its class, one byte */
static unsigned char tphz_is_class(void *component, int klass) {
    return ((unsigned char *)component)[TPHZ_CLASS] == (unsigned char)klass;
}
static unsigned char *tphz_manager;
static unsigned tphz_calls;
static void *tphz_old;
/* X4's slot 570 with the manager's player as the old one: no listener moves, the rescan (the zone from the manager's player). */
static void tphz_scan(void *source, void *old_player) {
    unsigned char *player = NULL, *zone = NULL;
    memcpy(&player, tphz_manager + PHZ_MANAGER_PLAYER, 8);
    tphz_calls++;
    tphz_old = old_player;
    zone = phz_zone_of(player);
    memcpy((unsigned char *)source + PHZ_ZONE, &zone, 8);
}
static unsigned char *tphz_held(const unsigned char *scanner) {
    unsigned char *h = NULL;
    memcpy(&h, scanner + PHZ_ZONE, 8);
    return h;
}
static void tphz_other_scan(void *source, void *old_player) {
    (void)source;
    (void)old_player;
    tphz_calls += 100;
}
static void tphz_fault_scan(void *source, void *old_player) {
    (void)source;
    (void)old_player;
    *(volatile int *)(uintptr_t)8 = 1;
}
static void test_pilot_hud_zone(void) {
    static unsigned char manager[0x100], p1[0x300], other[0x300], rooms[4][0x300], ships[4][0x300],
            zones[5][0x300], sector[0x300];
    static unsigned char nodes[3][0x60], scanners[4][0x60], room_scanner[0x60];
    static void *component_vt[0x11f0 / 8 + 1], *scan_vt[PHZ_SCAN_SLOT + 1], *other_vt[PHZ_SCAN_SLOT + 1],
            *fault_vt[PHZ_SCAN_SLOT + 1];
    static unsigned char *vectors[3][4];
    unsigned char *const saved_p1 = pslot_p1, **const saved_at = phz_manager_at;
    const void *const saved_scan = phz_scan;
    const int saved_on = phz_on;
    const LONG saved_open = pres_open;
    memset(component_vt, 0, sizeof(component_vt));
    component_vt[PHZ_IS_CLASS / 8] = (void *)tphz_is_class;
    scan_vt[PHZ_SCAN_SLOT] = (void *)tphz_scan;
    other_vt[PHZ_SCAN_SLOT] = (void *)tphz_other_scan;
    fault_vt[PHZ_SCAN_SLOT] = (void *)tphz_fault_scan;
    void *cvt = component_vt, *svt = scan_vt, *ovt = other_vt, *fvt = fault_vt, *none = NULL;
#define TPHZ_PUT(buffer, offset, value)                       \
    do {                                                      \
        void *v_ = (void *)(value);                           \
        memcpy((unsigned char *)(buffer) + (offset), &v_, 8); \
    } while (0)
    /* the components: zones 0 (slot 1's), 1..3 (the slots'), 4 (an outer zone without a sector); their parents */
    for (unsigned i = 0; i < 5; i++) {
        memcpy(zones[i], &cvt, 8);
        zones[i][TPHZ_CLASS] = PHZ_ZONE_CLASS;
        TPHZ_PUT(zones[i], PHZ_PARENT, sector);
        uint64_t id = 0x3d400u + i;
        memcpy(zones[i] + PHZ_ID, &id, 8);
    }
    memcpy(sector, &cvt, 8);
    sector[TPHZ_CLASS] = 0x58;
    TPHZ_PUT(sector, PHZ_PARENT, none);
    for (unsigned i = 0; i < 4; i++) {
        memcpy(rooms[i], &cvt, 8);
        rooms[i][TPHZ_CLASS] = 0x54;
        TPHZ_PUT(rooms[i], PHZ_PARENT, ships[i]);
        memcpy(ships[i], &cvt, 8);
        ships[i][TPHZ_CLASS] = 0x49;
        TPHZ_PUT(ships[i], PHZ_PARENT, zones[i]);
    }
    memcpy(p1, &cvt, 8);
    p1[TPHZ_CLASS] = 0x2e;
    TPHZ_PUT(p1, PHZ_PARENT, rooms[0]); /* X4's player in slot 1's cockpit */
    memcpy(other, &cvt, 8);
    other[TPHZ_CLASS] = 0x2e;
    TPHZ_PUT(other, PHZ_PARENT, rooms[1]);
    /* the manager: X4's player; the map: header at +0x20 (its left the root), root nodes[1] with nodes[0] left and nodes[2] right */
    memset(manager, 0, sizeof(manager));
    tphz_manager = manager;
    TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, p1);
    TPHZ_PUT(manager, PHZ_MAP_HEADER + PHZ_NODE_LEFT, nodes[1]);
    TPHZ_PUT(manager, PHZ_MAP_FIRST, nodes[0]);
    memset(nodes, 0, sizeof(nodes));
    TPHZ_PUT(nodes[1], PHZ_NODE_PARENT, manager + PHZ_MAP_HEADER);
    TPHZ_PUT(nodes[1], PHZ_NODE_LEFT, nodes[0]);
    TPHZ_PUT(nodes[1], PHZ_NODE_RIGHT, nodes[2]);
    TPHZ_PUT(nodes[0], PHZ_NODE_PARENT, nodes[1]);
    TPHZ_PUT(nodes[2], PHZ_NODE_PARENT, nodes[1]);
    /* the sources: node 0 a scanner and another source (a room scanner), node 1 a scanner X4 has not started, node 2 two scanners */
    vectors[0][0] = scanners[0];
    vectors[0][1] = room_scanner;
    vectors[1][0] = scanners[1];
    vectors[2][0] = scanners[2];
    vectors[2][1] = scanners[3];
    const unsigned sizes[3] = {2, 1, 2};
    for (unsigned i = 0; i < 3; i++) {
        TPHZ_PUT(nodes[i], PHZ_NODE_BEGIN, &vectors[i][0]);
        TPHZ_PUT(nodes[i], PHZ_NODE_END, &vectors[i][sizes[i]]);
    }
    for (unsigned i = 0; i < 4; i++) {
        memset(scanners[i], 0, sizeof(scanners[i]));
        memcpy(scanners[i], &svt, 8);
        scanners[i][PHZ_STARTED] = i != 1;
        TPHZ_PUT(scanners[i], PHZ_ZONE, zones[0]);
    }
    memset(room_scanner, 0, sizeof(room_scanner));
    memcpy(room_scanner, &ovt, 8);
    room_scanner[PHZ_STARTED] = 1;
    TPHZ_PUT(room_scanner, PHZ_ZONE, zones[0]);
    unsigned char *manager_at = manager;
    pslot_p1 = p1;
    phz_manager_at = &manager_at;
    phz_scan = (const void *)tphz_scan;
    phz_on = 1;
    phz_reset();
#define TPHZ_HELD(i) tphz_held(scanners[i])
    /* outside the scope: nothing */
    InterlockedExchange(&pres_open, 0);
    tphz_calls = 0;
    phz_scope_pass();
    assert(!tphz_calls && !phz_passes);
    const unsigned slots[3] = {2, 3, 8};
    for (unsigned j = 0; j < 3; j++) {
        const unsigned room = 1 + j % 3; /* slot k's room in its own ship and zone */
        (void)slots[j];
        InterlockedExchange(&pres_open, 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[room]); /* the scope: X4's player in slot k's room */
        const LONG64 rescans = phz_rescans;
        tphz_calls = 0;
        phz_scope_pass();
        assert(tphz_calls == 3 && tphz_old == p1 && phz_rescans == rescans + 3 && phz_last_scanners == 4);
        assert(TPHZ_HELD(0) == zones[room] && TPHZ_HELD(2) == zones[room] && TPHZ_HELD(3) == zones[room]);
        assert(TPHZ_HELD(1) == zones[0]); /* not started: X4 starts it */
        {
            unsigned char *h = NULL;
            memcpy(&h, room_scanner + PHZ_ZONE, 8);
            assert(h == zones[0]);
        } /* another source's slot 570: not asked */
        assert(phz_last_to == 0x3d400u + room);
        /* the same zone at the next frame: nothing */
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls && phz_rescans == rescans + 3);
        /* X4's own rescan outside the scope (slot 1's zone change): put right at the next pass in the scope */
        TPHZ_PUT(scanners[2], PHZ_ZONE, zones[0]);
        tphz_calls = 0;
        phz_scope_pass();
        assert(tphz_calls == 1 && TPHZ_HELD(2) == zones[room] && phz_last_from == 0x3d400u &&
               phz_last_to == 0x3d400u + room);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        InterlockedExchange(&pres_open, 0);
        for (unsigned i = 0; i < 4; i++) {
            if (i != 1) {
                TPHZ_PUT(scanners[i], PHZ_ZONE, zones[0]);
            }
        }
    }
    InterlockedExchange(&pres_open, 1);
    TPHZ_PUT(p1, PHZ_PARENT, rooms[1]);
    /* another player in the manager: left as it is */
    {
        const LONG64 other_count = phz_other;
        TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, other);
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls && phz_other == other_count + 1);
        TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, p1);
    }
    /* no zone above X4's player (a parent chain without one): nothing */
    {
        const LONG64 nozone = phz_nozone;
        TPHZ_PUT(p1, PHZ_PARENT, sector);
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls && phz_nozone == nozone + 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[1]);
    }
    /* off: nothing */
    phz_on = 0;
    tphz_calls = 0;
    {
        const LONG64 passes = phz_passes;
        phz_scope_pass();
        assert(!tphz_calls && phz_passes == passes);
    }
    phz_on = 1;
    {
        char row[160];
        assert(phz_status(row, sizeof(row)) && !strncmp(row, " hud_zone=1/", 12) &&
               strstr(row, "/3d400>3d403"));
    }
    /* a fault in X4's rescan: this module off on this client, counted; the next pass does nothing */
    {
        const LONG64 faults = phz_faults;
        phz_scan = (const void *)tphz_fault_scan;
        memcpy(scanners[0], &fvt, 8);
        phz_scope_pass();
        assert(!phz_on && phz_faults == faults + 1);
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls);
        memcpy(scanners[0], &svt, 8);
    }
#undef TPHZ_HELD
#undef TPHZ_PUT
    InterlockedExchange(&pres_open, saved_open);
    pslot_p1 = saved_p1;
    phz_manager_at = saved_at;
    phz_scan = saved_scan;
    phz_on = saved_on;
    phz_reset();
    printf("pilot hud zone: the zone scanners on slot k's zone in its scope (slots 2, 3, 8), X4's outside rescan put right, other sources, not started, another player, no zone, off, fault tests PASS\n");
}
/* The scanners' event handlers (slots 114 changedzone, 118 changedhighwaysection), the 3 Dec report: on client k (slots 2,
 * 3, 8) an event outside the scope runs no rescan (deferred) and the next scope pass takes slot k's zone; a deferred
 * section event rescans slot k's highway, at most once per PHZ_SECTION_PASSES passes, and nothing outside a highway; on
 * client 1 (and with another player in the manager) a section event outside a highway runs nothing, any other event runs
 * X4's handler with its arguments; every handler call holds the RNG word; the install is all or none and is undone. */
static unsigned tphz_zone_calls, tphz_section_calls;
static void *tphz_ev_args[4];
static double tphz_ev_time;
static uint64_t tphz_rng_value;
static uint64_t *tphz_rng(void) {
    return &tphz_rng_value;
}
static void tphz_zone_original(void *listener, void *sender, double time, void *zone, void *old_zone) {
    tphz_zone_calls++;
    tphz_ev_args[0] = listener;
    tphz_ev_args[1] = sender;
    tphz_ev_args[2] = zone;
    tphz_ev_args[3] = old_zone;
    tphz_ev_time = time;
    tphz_rng_value += 7;
}
static void tphz_section_original(void *listener, void *sender, double time) {
    tphz_section_calls++;
    tphz_ev_args[0] = listener;
    tphz_ev_args[1] = sender;
    tphz_ev_time = time;
    tphz_rng_value += 5;
}
static unsigned char tphz_is_highway(void *component, int klass) {
    (void)component;
    return klass == PHZ_ZONE_CLASS || klass == PHZ_HIGHWAY_CLASS;
}
static void test_pilot_hud_zone_events(void) {
    static unsigned char manager[0x100], p1[0x300], other[0x300], rooms[4][0x300], ships[4][0x300],
            zones[4][0x300], highway[0x300], sector[0x300];
    static unsigned char node[0x60], scanners[3][0x60];
    static void *component_vt[0x11f0 / 8 + 1], *highway_vt[0x11f0 / 8 + 1], *scan_vt[PHZ_SCAN_SLOT + 1],
            *event_vt[PHZ_VTABLES][PHZ_SECTION_SLOT + 1];
    static unsigned char *vector[3];
    unsigned char *const saved_p1 = pslot_p1, **const saved_at = phz_manager_at;
    const void *const saved_scan = phz_scan;
    const int saved_on = phz_on, saved_installed = phz_events_installed;
    const LONG saved_open = pres_open;
    void **saved_vtables[PHZ_VTABLES];
    memcpy(saved_vtables, phz_event_vtables, sizeof(saved_vtables));
    void *const saved_zone_original = phz_zone_original, *const saved_section_original = phz_section_original;
    uint64_t *(*const saved_rng)(void) = phz_rng_word;
    memset(component_vt, 0, sizeof(component_vt));
    component_vt[PHZ_IS_CLASS / 8] = (void *)tphz_is_class;
    memset(highway_vt, 0, sizeof(highway_vt));
    highway_vt[PHZ_IS_CLASS / 8] = (void *)tphz_is_highway;
    scan_vt[PHZ_SCAN_SLOT] = (void *)tphz_scan;
    void *cvt = component_vt, *hvt = highway_vt, *svt = scan_vt, *none = NULL;
#define TPHZ_PUT(buffer, offset, value)                       \
    do {                                                      \
        void *v_ = (void *)(value);                           \
        memcpy((unsigned char *)(buffer) + (offset), &v_, 8); \
    } while (0)
#define TPHZ_HELD(i) tphz_held(scanners[i])
    /* zones 0 (slot 1's) and 1..3 (the slots'), a highway; all in one sector; rooms 0..3 in ships 0..3 in zones 0..3 */
    for (unsigned i = 0; i < 4; i++) {
        memcpy(zones[i], &cvt, 8);
        zones[i][TPHZ_CLASS] = PHZ_ZONE_CLASS;
        TPHZ_PUT(zones[i], PHZ_PARENT, sector);
        uint64_t id = 0x3d400u + i;
        memcpy(zones[i] + PHZ_ID, &id, 8);
    }
    memcpy(highway, &hvt, 8);
    TPHZ_PUT(highway, PHZ_PARENT, sector);
    {
        uint64_t id = 0x5f000u;
        memcpy(highway + PHZ_ID, &id, 8);
    }
    memcpy(sector, &cvt, 8);
    sector[TPHZ_CLASS] = 0x58;
    TPHZ_PUT(sector, PHZ_PARENT, none);
    for (unsigned i = 0; i < 4; i++) {
        memcpy(rooms[i], &cvt, 8);
        rooms[i][TPHZ_CLASS] = 0x54;
        TPHZ_PUT(rooms[i], PHZ_PARENT, ships[i]);
        memcpy(ships[i], &cvt, 8);
        ships[i][TPHZ_CLASS] = 0x49;
        TPHZ_PUT(ships[i], PHZ_PARENT, zones[i]);
    }
    memcpy(p1, &cvt, 8);
    p1[TPHZ_CLASS] = 0x2e;
    TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
    memcpy(other, &cvt, 8);
    other[TPHZ_CLASS] = 0x2e;
    TPHZ_PUT(other, PHZ_PARENT, rooms[1]);
    /* the manager: X4's player, one node with the three scanners (all started, all on slot 1's zone) */
    memset(manager, 0, sizeof(manager));
    tphz_manager = manager;
    TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, p1);
    memset(node, 0, sizeof(node));
    TPHZ_PUT(manager, PHZ_MAP_HEADER + PHZ_NODE_LEFT, node);
    TPHZ_PUT(manager, PHZ_MAP_FIRST, node);
    TPHZ_PUT(node, PHZ_NODE_PARENT, manager + PHZ_MAP_HEADER);
    for (unsigned i = 0; i < 3; i++) {
        vector[i] = scanners[i];
        memset(scanners[i], 0, sizeof(scanners[i]));
        memcpy(scanners[i], &svt, 8);
        scanners[i][PHZ_STARTED] = 1;
        TPHZ_PUT(scanners[i], PHZ_ZONE, zones[0]);
    }
    TPHZ_PUT(node, PHZ_NODE_BEGIN, &vector[0]);
    TPHZ_PUT(node, PHZ_NODE_END, &vector[3]);
    unsigned char *manager_at = manager;
    pslot_p1 = p1;
    phz_manager_at = &manager_at;
    phz_scan = (const void *)tphz_scan;
    phz_events_installed = 0;
    /* the vtables as X4 has them: slots 114 and 118 X4's handler (here one per slot) */
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        memset(event_vt[i], 0, sizeof(event_vt[i]));
        event_vt[i][PHZ_ZONE_SLOT] = (void *)tphz_zone_original;
        event_vt[i][PHZ_SECTION_SLOT] = (void *)tphz_section_original;
        phz_event_vtables[i] = event_vt[i];
    }
    phz_zone_original = (void *)tphz_zone_original;
    phz_section_original = (void *)tphz_section_original;
    phz_rng_word = tphz_rng;
    /* the install: all or none (a slot not X4's: refused, every slot back) */
    event_vt[2][PHZ_SECTION_SLOT] = (void *)tphz_scan;
    assert(!phz_events_install() && !phz_events_installed);
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        assert(event_vt[i][PHZ_ZONE_SLOT] == (void *)tphz_zone_original &&
               (i == 2 || event_vt[i][PHZ_SECTION_SLOT] == (void *)tphz_section_original));
    }
    event_vt[2][PHZ_SECTION_SLOT] = (void *)tphz_section_original;
    assert(phz_events_install() && phz_events_installed && phz_events_intact() && phz_events_install());
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        assert(event_vt[i][PHZ_ZONE_SLOT] == (void *)phz_on_zone &&
               event_vt[i][PHZ_SECTION_SLOT] == (void *)phz_on_section);
    }
    phz_on = 1;
    phz_reset();
#define TPHZ_ZONE_EVENT(listener) \
    ((phz_zone_fn)event_vt[1][PHZ_ZONE_SLOT])((listener), p1, 12.5, zones[1], zones[0])
#define TPHZ_SECTION_EVENT(listener) ((phz_section_fn)event_vt[3][PHZ_SECTION_SLOT])((listener), p1, 13.5)
    const unsigned slots[3] = {2, 3, 8};
    for (unsigned j = 0; j < 3; j++) {
        const unsigned room = 1 + j;
        (void)slots[j]; /* slot k's room in its own ship and zone */
        phz_reset(); /* this client's counters from 0, no forced rescan yet */
        /* client k outside its scope: neither event runs X4's rescan, the RNG word untouched */
        InterlockedExchange(&pres_open, 0);
        tphz_zone_calls = tphz_section_calls = 0;
        tphz_rng_value = 0x1234;
        const LONG64 deferred = phz_ev_deferred;
        TPHZ_ZONE_EVENT(scanners[0]);
        TPHZ_SECTION_EVENT(scanners[1]);
        assert(!tphz_zone_calls && !tphz_section_calls && tphz_rng_value == 0x1234 &&
               phz_ev_deferred == deferred + 2);
        assert(phz_deferred == (PHZ_DEFER_ZONE | PHZ_DEFER_SECTION));
        /* the scope pass: slot k's zone (not a highway), the section event dropped, no forced rescan */
        InterlockedExchange(&pres_open, 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[room]);
        {
            const LONG64 rescans = phz_rescans, forced = phz_ev_forced;
            tphz_calls = 0;
            phz_scope_pass();
            assert(tphz_calls == 3 && phz_rescans == rescans + 3 && phz_ev_forced == forced && !phz_deferred);
            for (unsigned i = 0; i < 3; i++) {
                assert(TPHZ_HELD(i) == zones[room]);
            }
        }
        /* a section event again: slot k not in a highway, so the next pass rescans nothing */
        InterlockedExchange(&pres_open, 0);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        TPHZ_SECTION_EVENT(scanners[2]);
        assert(!tphz_section_calls && phz_deferred == PHZ_DEFER_SECTION);
        InterlockedExchange(&pres_open, 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[room]);
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls && !phz_deferred);
        /* slot k's ship in a highway: the pass takes the highway; a section event then rescans all three, once per interval */
        TPHZ_PUT(ships[room], PHZ_PARENT, highway);
        tphz_calls = 0;
        phz_scope_pass();
        assert(tphz_calls == 3 && TPHZ_HELD(0) == highway && phz_last_to == 0x5f000u);
        tphz_calls = 0;
        phz_scope_pass();
        assert(!tphz_calls); /* no event: nothing */
        InterlockedExchange(&pres_open, 0);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        TPHZ_SECTION_EVENT(scanners[0]);
        InterlockedExchange(&pres_open, 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[room]);
        {
            const LONG64 forced = phz_ev_forced;
            tphz_calls = 0;
            phz_scope_pass();
            assert(tphz_calls == 3 && phz_ev_forced == forced + 1 && !phz_deferred &&
                   TPHZ_HELD(2) == highway);
            /* the next event right after: kept for later, forced again PHZ_SECTION_PASSES passes after the last */
            const LONG64 at = phz_passes;
            InterlockedExchange(&pres_open, 0);
            TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
            TPHZ_SECTION_EVENT(scanners[0]);
            InterlockedExchange(&pres_open, 1);
            TPHZ_PUT(p1, PHZ_PARENT, rooms[room]);
            unsigned waited = 0;
            for (tphz_calls = 0; !tphz_calls && waited < 2u * PHZ_SECTION_PASSES; waited++) {
                phz_scope_pass();
                if (!tphz_calls) {
                    assert(phz_deferred == PHZ_DEFER_SECTION);
                }
            }
            assert(tphz_calls == 3 && phz_passes == at + (LONG64)PHZ_SECTION_PASSES &&
                   phz_ev_forced == forced + 2 && !phz_deferred);
        }
        /* back out of the highway; the scope closes with X4's player in slot 1's room */
        TPHZ_PUT(ships[room], PHZ_PARENT, zones[room]);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        InterlockedExchange(&pres_open, 0);
        for (unsigned i = 0; i < 3; i++) {
            TPHZ_PUT(scanners[i], PHZ_ZONE, zones[0]);
        }
    }
    /* client k inside its scope: X4's handler runs (the walk finds slot k's zone there), its RNG draw held */
    {
        InterlockedExchange(&pres_open, 1);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[2]);
        tphz_zone_calls = 0;
        tphz_rng_value = 0x55;
        const LONG64 moved = phz_ev_rng;
        TPHZ_ZONE_EVENT(scanners[1]);
        assert(tphz_zone_calls == 1 && tphz_ev_args[0] == scanners[1] && tphz_ev_args[1] == p1 &&
               tphz_ev_args[2] == zones[1] && tphz_ev_args[3] == zones[0]);
        assert(tphz_ev_time == 12.5 && tphz_rng_value == 0x55 && phz_ev_rng == moved + 1 && !phz_deferred);
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        InterlockedExchange(&pres_open, 0);
    }
    /* client k with another player in the manager: as client 1 (below) */
    {
        TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, other);
        tphz_zone_calls = tphz_section_calls = 0;
        const LONG64 skipped = phz_ev_skipped;
        TPHZ_SECTION_EVENT(scanners[0]);
        TPHZ_ZONE_EVENT(scanners[0]);
        assert(!tphz_section_calls && tphz_zone_calls == 1 && phz_ev_skipped == skipped + 1 && !phz_deferred);
        TPHZ_PUT(manager, PHZ_MANAGER_PLAYER, p1);
    }
    /* client 1: X4's handlers, a section event only in a highway, every call's RNG draw held */
    phz_on = 0;
    {
        tphz_zone_calls = tphz_section_calls = 0;
        tphz_rng_value = 9;
        const LONG64 skipped = phz_ev_skipped, moved = phz_ev_rng, deferred = phz_ev_deferred;
        TPHZ_ZONE_EVENT(scanners[2]);
        assert(tphz_zone_calls == 1 && tphz_ev_args[0] == scanners[2] && tphz_ev_args[2] == zones[1] &&
               tphz_ev_args[3] == zones[0] && tphz_rng_value == 9 && phz_ev_rng == moved + 1);
        TPHZ_SECTION_EVENT(scanners[2]);
        assert(!tphz_section_calls && phz_ev_skipped == skipped + 1); /* player 1 in zone 0 */
        TPHZ_PUT(ships[0], PHZ_PARENT, highway);
        TPHZ_SECTION_EVENT(scanners[2]); /* player 1 in a highway */
        assert(tphz_section_calls == 1 && tphz_ev_args[0] == scanners[2] && tphz_ev_args[1] == p1 &&
               tphz_ev_time == 13.5 && tphz_rng_value == 9 && phz_ev_rng == moved + 2);
        TPHZ_PUT(ships[0], PHZ_PARENT, zones[0]);
        TPHZ_PUT(p1, PHZ_PARENT, sector);
        TPHZ_SECTION_EVENT(scanners[2]);
        assert(tphz_section_calls == 2); /* no zone: X4's */
        TPHZ_PUT(p1, PHZ_PARENT, rooms[0]);
        assert(phz_ev_deferred == deferred && !phz_deferred);
    }
    {
        char row[200];
        assert(phz_status(row, sizeof(row)) && strstr(row, " hud_events=1/"));
    }
    /* the uninstall: X4's handlers back */
    phz_events_uninstall();
    assert(!phz_events_installed && phz_events_intact());
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        assert(event_vt[i][PHZ_ZONE_SLOT] == (void *)tphz_zone_original &&
               event_vt[i][PHZ_SECTION_SLOT] == (void *)tphz_section_original);
    }
#undef TPHZ_SECTION_EVENT
#undef TPHZ_ZONE_EVENT
#undef TPHZ_HELD
#undef TPHZ_PUT
    InterlockedExchange(&pres_open, saved_open);
    pslot_p1 = saved_p1;
    phz_manager_at = saved_at;
    phz_scan = saved_scan;
    phz_on = saved_on;
    memcpy(phz_event_vtables, saved_vtables, sizeof(saved_vtables));
    phz_events_installed = saved_installed;
    phz_zone_original = saved_zone_original;
    phz_section_original = saved_section_original;
    phz_rng_word = saved_rng;
    phz_reset();
    printf("pilot hud zone events: X4's rescans from events deferred on client k outside its scope (slots 2, 3, 8), its highway rescanned once per interval, nothing outside a highway, client 1's section events only in a highway, the RNG held, install all or none PASS\n");
}
static void test_pilot_hud_zone_image(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[32];
    assert(fread(&dos, 1, sizeof(dos), f) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           !fseek(f, dos.e_lfanew, SEEK_SET));
    assert(fread(&nt, 1, sizeof(nt), f) == sizeof(nt) && x4_select_timestamp(nt.FileHeader.TimeDateStamp) &&
           nt.FileHeader.NumberOfSections <= 32);
    unsigned count = nt.FileHeader.NumberOfSections;
    assert(fread(sections, sizeof(*sections), count, f) == count);
    static unsigned char bytes[0x400];
    for (unsigned i = 0; i < PHZ_PIN_COUNT; i++) {
        assert(test_pnat_file_bytes(f, sections, count, phz_pin_table[i].rva, phz_pin_table[i].size, bytes) &&
               hash_ok(bytes, phz_pin_table[i].size, phz_pin_table[i].sha));
    }
    /* the four classes (their type descriptors' names), slot 570 the scanner's rescan and slot 569 its start */
    static const char *const names[PHZ_VTABLES] = {
            ".?AVAdjacentZoneScanner@ICom@UI@@", ".?AVBasicMessageSource@ICom@UI@@",
            ".?AVFastObjectSource@ICom@UI@@", ".?AVPlayerCapShipSource@ICom@UI@@"};
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        uint64_t col_va = 0, v = 0;
        unsigned td = 0;
        char text[64];
        assert(test_pnat_file_raw(f, sections, count, x4_rva(phz_vtables[i]) - 8, 8, bytes));
        memcpy(&col_va, bytes, 8);
        assert(test_pnat_file_raw(f, sections, count, (unsigned)(col_va - 0x140000000ULL) + 12, 4, bytes));
        memcpy(&td, bytes, 4);
        assert(test_pnat_file_raw(f, sections, count, td + 16, sizeof(text), (unsigned char *)text));
        text[sizeof(text) - 1] = 0;
        assert(!strcmp(text, names[i]));
        assert(test_pnat_file_bytes(f, sections, count, phz_vtables[i] + 8u * 569u, 16, bytes));
        memcpy(&v, bytes, 8);
        assert(v == 0x140000000ULL + x4_rva(0xad8f00u));
        memcpy(&v, bytes + 8, 8);
        assert(v == 0x140000000ULL + x4_rva(PHZ_SCAN));
        /* slots 114 (changedzone) and 118 (changedhighwaysection): the handler 0xad92e0 */
        assert(test_pnat_file_bytes(f, sections, count, phz_vtables[i] + 8u * PHZ_ZONE_SLOT, 8, bytes));
        memcpy(&v, bytes, 8);
        assert(v == 0x140000000ULL + x4_rva(PHZ_EVENT));
        assert(test_pnat_file_bytes(f, sections, count, phz_vtables[i] + 8u * PHZ_SECTION_SLOT, 8, bytes));
        memcpy(&v, bytes, 8);
        assert(v == 0x140000000ULL + x4_rva(PHZ_EVENT));
    }
    /* the two events: U::ChangedHighwaySectionEvent (vtable 0x2b18578: slot 1 its id 0x4b, slot 2 the dispatch 0x5be230 to +0x3b0)
     * and U::ChangedZoneEvent (vtable 0x2ba9a88: slot 1 its id 0x57, slot 2 the dispatch 0x9b5020 reading +0x390) */
    {
        static const struct {
            unsigned vtable, id_fn, dispatch;
            unsigned char id;
        } events[] = {{0x2b18578u, 0x5be220u, PHZ_SECTION_DISPATCH, 0x4b},
                      {0x2ba9a88u, 0x6a0e00u, 0x9b5020u, 0x57}};
        for (unsigned i = 0; i < 2; i++) {
            uint64_t v = 0;
            const unsigned char ret[6] = {0xb8, events[i].id, 0, 0, 0, 0xc3};
            assert(test_pnat_file_bytes(f, sections, count, events[i].vtable + 8u, 16, bytes));
            memcpy(&v, bytes, 8);
            assert(v == 0x140000000ULL + x4_rva(events[i].id_fn));
            memcpy(&v, bytes + 8, 8);
            assert(v == 0x140000000ULL + x4_rva(events[i].dispatch));
            assert(test_pnat_file_bytes(f, sections, count, events[i].id_fn, 6, bytes) &&
                   !memcmp(bytes, ret, 6));
        }
    }
    /* the handler: movaps xmm1, xmm2 and jmp the rescan; the dispatches' slots */
    {
        int32_t r = 0;
        assert(test_pnat_file_bytes(f, sections, count, PHZ_EVENT, 8, bytes) && bytes[0] == 0x0f &&
               bytes[1] == 0x28 && bytes[2] == 0xca && bytes[3] == 0xe9);
        memcpy(&r, bytes + 4, 4);
        assert(X4REL(PHZ_EVENT + 8u, r) == 0xad8f30u);
    }
    {
        static const unsigned char section_jump[7] = {0x48, 0xff, 0xa0, 0xb0, 0x03, 0, 0},
                                   zone_load[7] = {0x4c, 0x8b, 0xb8, 0x90, 0x03, 0, 0};
        assert(test_pnat_file_bytes(f, sections, count, 0x5be23cu, 7, bytes) &&
               !memcmp(bytes, section_jump, 7));
        assert(test_pnat_file_bytes(f, sections, count, 0x9b505au, 7, bytes) && !memcmp(bytes, zone_load, 7));
    }
/* rip-relative loads of the manager: the rescan, slot 570, and the UI controller's copy of [0x6cf2788] */
#define TPHZ_RIP(site, len, target)                                             \
    do {                                                                        \
        int32_t r_;                                                             \
        assert(test_pnat_file_bytes(f, sections, count, (site), (len), bytes)); \
        memcpy(&r_, bytes + (len) - 4, 4);                                      \
        assert(X4REL((unsigned)((site) + (len)), r_) == (unsigned)(target));    \
    } while (0)
    TPHZ_RIP(0xad8f59u, 7, PHZ_MANAGER);
    TPHZ_RIP(0xad8dcfu, 7, PHZ_MANAGER);
    TPHZ_RIP(0xb3b7eeu, 7, PHZ_MANAGER);
    TPHZ_RIP(0xb3b7e7u, 7, 0x6cf2788u);
#undef TPHZ_RIP
    /* the rescan: the manager's player (+0x60), IsOfClass 0x6d (vtable +0x11e8) up the parents (+0x70), the scanner's zone +0x28 */
    static const struct {
        unsigned rva;
        unsigned char size, code[8];
    } sites[] = {
            {0xad8f60u, 4, {0x48, 0x8b, 0x70, 0x60}},
            {0xad8f73u, 5, {0xba, 0x6d, 0, 0, 0}},
            {0xad8f7bu, 6, {0xff, 0x90, 0xe8, 0x11, 0, 0}},
            {0xad8f85u, 4, {0x48, 0x8b, 0x76, 0x70}},
            {0xad8f90u, 4, {0x49, 0x8b, 0x7e, 0x28}},
            /* slot 569: +0x18, then slot 570 (+0x11d0) */
            {0xad8f06u, 4, {0x80, 0x79, 0x18, 0}},
            {0xad8f14u, 6, {0xff, 0x90, 0xd0, 0x11, 0, 0}},
            /* slot 570: the manager's player, compared with the old one; the thread's time; the rescan */
            {0xad8ddcu, 4, {0x48, 0x8b, 0x5b, 0x60}},
            {0xad8ed2u, 5, {0xb8, 0, 3, 0, 0}},
            {0xad8eeeu, 5, {0xe9, 0x3d, 0, 0, 0}},
            /* the setter's walk: the header +0x20, the first node at header +0x20, a node's sources +0x28..+0x30, slot 570 */
            {0xaea58cu, 4, {0x4c, 0x8d, 0x73, 0x20}},
            {0xaea590u, 4, {0x49, 0x8b, 0x5e, 0x20}},
            {0xaea5a0u, 4, {0x48, 0x8b, 0x6b, 0x30}},
            {0xaea5a4u, 4, {0x48, 0x8b, 0x73, 0x28}},
            {0xaea5b9u, 6, {0xff, 0x90, 0xd0, 0x11, 0, 0}}};
    for (unsigned i = 0; i < sizeof(sites) / sizeof(*sites); i++) {
        assert(test_pnat_file_bytes(f, sections, count, sites[i].rva, sites[i].size, bytes) &&
               !memcmp(bytes, sites[i].code, sites[i].size));
    }
    fclose(f);
    printf("pilot hud zone image: pins, the four scanner classes' slots 569/570 and 114/118, the two events' dispatch, the manager's loads and offsets PASS\n");
}
