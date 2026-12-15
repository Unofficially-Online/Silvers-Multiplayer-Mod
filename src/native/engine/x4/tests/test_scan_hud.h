/* The scan on its own player's screen (native_gate_scan_mode_hud): player 1's scan events
 * kept from a HUD listener on a client of slot 2..N, the own slot's edges handed to the HUD
 * listeners of X4's own player by their typed handlers, the presentation scope's scan target
 * and progress; slots 2, 3 and 8, and the refusals. */
static unsigned test_scm_hud_passed, test_scm_hud_calls[SCM_HUD_KINDS];
static void *test_scm_hud_last_listener, *test_scm_hud_last_target, *test_scm_hud_last_ship;
static double test_scm_hud_last_time;
static void test_scm_hud_original(void *event, void *listener, void *source, double time) {
    (void)event;
    (void)listener;
    (void)source;
    (void)time;
    ++test_scm_hud_passed;
}
static void test_scm_hud_handler(unsigned kind, void *listener, void *source, double time, void *ship,
                                 void *target) {
    assert(source == (void *)test_scm_p1);
    ++test_scm_hud_calls[kind];
    test_scm_hud_last_listener = listener;
    test_scm_hud_last_time = time;
    test_scm_hud_last_ship = ship;
    test_scm_hud_last_target = target;
}
static void test_scm_hud_h0(void *l, void *s, double t, void *ship, void *target) {
    test_scm_hud_handler(SCM_HUD_STARTED, l, s, t, ship, target);
}
static void test_scm_hud_h1(void *l, void *s, double t, void *ship, void *target) {
    test_scm_hud_handler(SCM_HUD_FINISHED, l, s, t, ship, target);
}
static void test_scm_hud_h2(void *l, void *s, double t, void *ship, void *target) {
    test_scm_hud_handler(SCM_HUD_ABORTED, l, s, t, ship, target);
}
/* Listener objects: their first word is the class's vtable in the image (a HUD one, or
 * another listener's). */
static void *test_scm_hud_ui[SCM_HUD_KINDS], *test_scm_hud_other[SCM_HUD_KINDS],
        *test_scm_hud_other_vtable[0x100];
static unsigned char test_scm_hud_entry[SCM_HUD_KINDS][0x28];
static void *test_scm_hud_vector[SCM_HUD_KINDS][2];
static unsigned test_scm_hud_lookups;
static unsigned char *test_scm_hud_lookup(void *source, unsigned type, unsigned char create) {
    ++test_scm_hud_lookups;
    assert(source == (void *)test_scm_p1 && !create);
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        if (type == scm_hud_kind[i].type) {
            return test_scm_hud_entry[i];
        }
    }
    assert(0);
    return NULL;
}
static int test_scm_level_p1, test_scm_level_own;
static void *test_scm_level_last;
static int test_scm_level(void *player, void *component) {
    (void)component;
    test_scm_level_last = player;
    return player == (void *)test_scm_p1 ? test_scm_level_p1 : test_scm_level_own;
}
static unsigned test_scm_hud_sum(void) {
    return test_scm_hud_calls[0] + test_scm_hud_calls[1] + test_scm_hud_calls[2];
}
static void test_scm_case_dispatch(void) {
    /* Dispatch, on a client of slot 2, 3 and 8: player 1's event (as its object or its ID) is
     * kept from a HUD listener; another listener, another source, client 1, the switch off: X4's
     * own hand-over. */
    for (unsigned k = 2; k <= PILOT_SLOTS; k += (k == 2 ? 1u : PILOT_SLOTS - 3u)) {
        pstk_capture_slot = k;
        for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
            const LONG64 kept = scm_hud.kept;
            const unsigned passed = test_scm_hud_passed;
            scm_hud_mine[i](NULL, &test_scm_hud_ui[i], test_scm_p1, 1.0);
            scm_hud_mine[i](NULL, &test_scm_hud_ui[i], (void *)(uintptr_t)0x7001, 1.0);
            assert(scm_hud.kept == kept + 2 && test_scm_hud_passed == passed);
            scm_hud_mine[i](NULL, &test_scm_hud_other[i], test_scm_p1, 1.0);
            scm_hud_mine[i](NULL, &test_scm_hud_ui[i], test_scm_p2, 1.0);
            scm_hud_mine[i](NULL, &test_scm_hud_ui[(i + 1) % SCM_HUD_KINDS], test_scm_p1, 1.0);
            assert(scm_hud.kept == kept + 2 && test_scm_hud_passed == passed + 3);
        }
    }
    pstk_capture_slot = 1;
    scm_hud_started(NULL, &test_scm_hud_ui[0], test_scm_p1, 1.0);
    assert(test_scm_hud_passed == 3 * 3 * 3 + 1);
    pstk_capture_slot = 2;
    scm_hud.on = 0;
    scm_hud_started(NULL, &test_scm_hud_ui[0], test_scm_p1, 1.0);
    assert(test_scm_hud_passed == 3 * 3 * 3 + 2);
    scm_hud.on = 1;
    assert(!test_scm_hud_sum());
}
static void test_scm_case_edges(unsigned char *ship_a, unsigned char *ship_b, unsigned char *target_a,
                                unsigned char *target_b) {
    /* The own slot's edges (slots 2, 3, 8): a start with its target, a finish the step made, an
     * abort, a new target over a running scan; to the HUD listener only (the MD cue's handler is
     * never called: its vtable is not a HUD one). */
    for (unsigned k = 2; k <= PILOT_SLOTS; k += (k == 2 ? 1u : PILOT_SLOTS - 3u)) {
        unsigned char *const own = test_scm_p2;
        void *t = target_a;
        const unsigned before = test_scm_hud_sum();
        pstk_capture_slot = k;
        scm_hud.target = NULL;
        memset(own + SCM_TARGET, 0, 8);
        scm_hud_edges(k, own, ship_a, 5.0);
        assert(test_scm_hud_sum() == before);
        memcpy(own + SCM_TARGET, &t, 8);
        scm_hud_edges(k, own, ship_a, 5.0);
        assert(test_scm_hud_calls[SCM_HUD_STARTED] == 1 && test_scm_hud_last_target == target_a &&
               test_scm_hud_last_ship == ship_a && test_scm_hud_last_time == 5.0 &&
               test_scm_hud_last_listener == &test_scm_hud_ui[SCM_HUD_STARTED]);
        scm_hud_edges(k, own, ship_a, 5.1);
        assert(test_scm_hud_sum() == before + 1);
        memset(own + SCM_TARGET, 0, 8);
        scm_hud.finished_player = own;
        scm_hud_edges(k, own, ship_a, 7.0);
        assert(test_scm_hud_calls[SCM_HUD_FINISHED] == 1 && !test_scm_hud_last_target &&
               !scm_hud.finished_player);
        memcpy(own + SCM_TARGET, &t, 8);
        scm_hud_edges(k, own, ship_a, 8.0);
        memset(own + SCM_TARGET, 0, 8);
        scm_hud_edges(k, own, ship_a, 9.0);
        assert(test_scm_hud_calls[SCM_HUD_STARTED] == 2 && test_scm_hud_calls[SCM_HUD_ABORTED] == 1);
        memcpy(own + SCM_TARGET, &t, 8);
        scm_hud_edges(k, own, ship_a, 10.0);
        t = target_b;
        memcpy(own + SCM_TARGET, &t, 8);
        scm_hud_edges(k, own, ship_b, 10.1);
        assert(test_scm_hud_calls[SCM_HUD_STARTED] == 4 && test_scm_hud_calls[SCM_HUD_ABORTED] == 1 &&
               test_scm_hud_last_target == target_b);
        /* another slot's scan on this client, slot 1's: never on this HUD */
        scm_hud_edges(k == 2 ? 3u : 2u, own, ship_a, 11.0);
        scm_hud_edges(1, own, ship_a, 11.0);
        assert(test_scm_hud_sum() == before + 6);
        memset(own + SCM_TARGET, 0, 8);
        scm_hud_edges(k, own, ship_b, 12.0);
        assert(test_scm_hud_calls[SCM_HUD_ABORTED] == 2);
        assert(scm_hud.delivered[SCM_HUD_STARTED] == 4 && scm_hud.delivered[SCM_HUD_FINISHED] == 1 &&
               scm_hud.delivered[SCM_HUD_ABORTED] == 2);
        memset(test_scm_hud_calls, 0, sizeof(test_scm_hud_calls));
        memset((void *)scm_hud.delivered, 0, sizeof(scm_hud.delivered));
    }
}
static void test_scm_case_frame(unsigned char *ship_a) {
    /* Through the slot's frame: the step finishes the scan and the edge says finished (slot 2,
     * the step's own test). */
    {
        const int armed_was = scm_armed, on_was = scm_scan_on;
        const scm_fns fn_was = scm_fn;
        void *t = test_scm_target;
        const float almost = 0.999f;
        const int level = 1;
        const double none = -1.0;
        memset(&pslots[2], 0, sizeof(pslots[2]));
        pslots[2].player = test_scm_p2;
        pslots[2].ship = ship_a;
        pslots[2].seated = 1;
        scm_armed = 1;
        scm_scan_on = 1;
        scm_fn.can = test_scm_can;
        scm_fn.abort = test_scm_abort;
        scm_fn.finish = test_scm_finish;
        test_scm_can_answer = 1;
        test_scm_target[SCM_ALIVE] = 1;
        pstk_capture_slot = 2;
        scm_hud.target = NULL;
        memcpy(test_scm_p2 + SCM_TARGET, &t, 8);
        memcpy(test_scm_p2 + SCM_PROGRESS, &almost, 4);
        memcpy(test_scm_p2 + SCM_LEVEL, &level, 4);
        memcpy(test_scm_p2 + SCM_GRACE, &none, 8);
        scm_hud.target = test_scm_target;
        const unsigned finishes = test_scm_finishes;
        assert(scm_frame_slot(2, 30.0) && test_scm_finishes == finishes + 1 &&
               test_scm_hud_calls[SCM_HUD_FINISHED] == 1 && !scm_hud.target);
        /* on another client the same frame says nothing to its HUD */
        memcpy(test_scm_p2 + SCM_TARGET, &t, 8);
        memcpy(test_scm_p2 + SCM_PROGRESS, &almost, 4);
        scm_hud.target = NULL;
        pstk_capture_slot = 3;
        assert(scm_frame_slot(2, 31.0) && test_scm_hud_calls[SCM_HUD_FINISHED] == 1 &&
               !test_scm_hud_calls[SCM_HUD_STARTED] && !scm_hud.finished_player);
        scm_armed = armed_was;
        scm_scan_on = on_was;
        scm_fn = fn_was;
        memset(test_scm_hud_calls, 0, sizeof(test_scm_hud_calls));
    }
}
static void test_scm_case_scope(unsigned char *target_a, unsigned char *target_b, const pslot_slot *saved) {
    /* The presentation scope of slot k (2, 3, 8): X4's own player shows slot k's scan, its
     * progress while there is one; every byte back at the exit. Slot 1, the switch off: nothing. */
    for (unsigned k = 2; k <= PILOT_SLOTS; k += (k == 2 ? 1u : PILOT_SLOTS - 3u)) {
        unsigned char *const own = test_scm_p2;
        void *mine = target_a, *theirs = target_b, *read = NULL;
        const float p1_progress = 0.25f, own_progress = 0.6f;
        float shown = 0;
        memset(&pslots[k], 0, sizeof(pslots[k]));
        pslots[k].player = own;
        memcpy(test_scm_p1 + SCM_TARGET, &theirs, 8);
        memcpy(test_scm_p1 + SCM_PROGRESS, &p1_progress, 4);
        memcpy(own + SCM_TARGET, &mine, 8);
        memcpy(own + SCM_PROGRESS, &own_progress, 4);
        scm_present_enter(test_scm_p1, k);
        memcpy(&read, test_scm_p1 + SCM_TARGET, 8);
        memcpy(&shown, test_scm_p1 + SCM_PROGRESS, 4);
        assert(read == target_a && shown == 0.6f && scm_hud.open);
        scm_present_enter(test_scm_p1, k);
        assert(scm_hud.presented == 1);
        scm_present_leave(test_scm_p1);
        memcpy(&read, test_scm_p1 + SCM_TARGET, 8);
        memcpy(&shown, test_scm_p1 + SCM_PROGRESS, 4);
        assert(read == target_b && shown == 0.25f && !scm_hud.open);
        /* slot k scans nothing: player 1's scan is hidden, the progress field (the long-range
         * charge's too) left as it is */
        memset(own + SCM_TARGET, 0, 8);
        scm_present_enter(test_scm_p1, k);
        memcpy(&read, test_scm_p1 + SCM_TARGET, 8);
        memcpy(&shown, test_scm_p1 + SCM_PROGRESS, 4);
        assert(!read && shown == 0.25f);
        scm_present_leave(test_scm_p1);
        memcpy(&read, test_scm_p1 + SCM_TARGET, 8);
        assert(read == target_b);
        scm_present_enter(test_scm_p1, 1);
        assert(!scm_hud.open);
        scm_hud.on = 0;
        scm_present_enter(test_scm_p1, k);
        assert(!scm_hud.open);
        scm_hud.on = 1;
        scm_present_leave(test_scm_p1);
        memcpy(&read, test_scm_p1 + SCM_TARGET, 8);
        assert(read == target_b);
        scm_hud.presented = 0;
        pslots[k] = k == 2 ? saved[0] : k == 3 ? saved[1] : saved[2];
    }
}
static void test_scm_case_levels(unsigned char *target_a, const pslot_slot *saved) {
    /* What a scan unlocked: inside client k's presentation scope (slots 2, 3, 8), on the frame
     * thread, X4's own player's discovered level of a component is the higher of player 1's and
     * slot k's; outside the scope, on another thread, for another player: X4's answer. */
    {
        const DWORD ui_was = ui_thread;
        scm_levels.original = test_scm_level;
        scm_levels.installed = 1;
        ui_thread = GetCurrentThreadId();
        scm_levels.asks = scm_levels.raised = 0;
        for (unsigned k = 2; k <= PILOT_SLOTS; k += (k == 2 ? 1u : PILOT_SLOTS - 3u)) {
            memset(&pslots[k], 0, sizeof(pslots[k]));
            pslots[k].player = test_scm_p2;
            memset(test_scm_p2 + SCM_TARGET, 0, 8);
            test_scm_level_p1 = 1;
            test_scm_level_own = 3;
            assert(scm_level(test_scm_p1, target_a) == 1);
            scm_present_enter(test_scm_p1, k);
            assert(scm_levels.own == test_scm_p2);
            assert(scm_level(test_scm_p1, target_a) == 3);
            test_scm_level_own = -1;
            assert(scm_level(test_scm_p1, target_a) == 1);
            test_scm_level_own = 6;
            test_scm_level_p1 = 6;
            assert(scm_level(test_scm_p1, target_a) == 6);
            assert(scm_level(test_scm_p2, target_a) == 6 && test_scm_level_last == test_scm_p2);
            ui_thread = GetCurrentThreadId() + 1;
            test_scm_level_own = 5;
            test_scm_level_p1 = 0;
            assert(scm_level(test_scm_p1, target_a) == 0);
            ui_thread = GetCurrentThreadId();
            scm_present_leave(test_scm_p1);
            assert(!scm_levels.own && scm_level(test_scm_p1, target_a) == 0);
            pslots[k] = k == 2 ? saved[0] : k == 3 ? saved[1] : saved[2];
            scm_hud.presented = 0;
        }
        assert(scm_levels.asks == 3 * 3 && scm_levels.raised == 3);
        scm_levels.installed = 0;
        scm_levels.original = NULL;
        scm_levels.asks = scm_levels.raised = 0;
        ui_thread = ui_was;
        memset(test_scm_p1 + SCM_TARGET, 0, 8);
    }
}
static void test_scm_case_fault(unsigned char *ship_a, unsigned char *target_a) {
    /* A fault in the hand-over (a listener vector that is not readable) is counted, not fatal. */
    {
        memset(test_scm_hud_entry[0] + 8, 0, 16);
        void *bad = (void *)(uintptr_t)0x10, *badend = (void *)(uintptr_t)0x18;
        memcpy(test_scm_hud_entry[0] + 8, &bad, 8);
        memcpy(test_scm_hud_entry[0] + 0x10, &badend, 8);
        scm_hud_deliver(SCM_HUD_STARTED, ship_a, target_a, 1.0);
        assert(!test_scm_hud_sum() && scm_hud.faults == 1);
    }
}
static void test_scm_case_arm(void) {
    /* Arming: off by the switch, without the deep scan, without the pins (a synthetic image):
     * X4's HUD as it was. */
    {
        const uint64_t issued_was = stats.issued;
        const DWORD ui_was = ui_thread;
        const uint32_t active_was = stats.active;
        const int pnat_was = pnat_armed, mode_was = pnat_mode, uirep_was = uirep_armed,
                  pins_was = scm_pins_checked, scan_pins_was = scm_scan_pins_checked;
        const unsigned families_was = uirep_families;
        scm_hud.on = 0;
        scm_hud.lookup = NULL;
        scm_armed = 0;
        pnat_armed = 1;
        pnat_mode = PNAT_MODE_STOCK;
        uirep_armed = 1;
        ui_thread = GetCurrentThreadId();
        stats.active = 1;
        stats.issued = 0;
        scm_pins_checked = 1;
        uirep_families = UIREP_FAMILY_TRAVEL;
        scm_hud.wanted = 0;
        assert(scm_arm() && !scm_hud.on && !strcmp(scm_hud.why, "off"));
        scm_stop();
        scm_hud.wanted = 1;
        assert(scm_arm() && !scm_hud.on && !strcmp(scm_hud.why, "needs_scan"));
        scm_stop();
        uirep_families = UIREP_FAMILY_TRAVEL | UIREP_FAMILY_FLIGHT;
        scm_scan_pins_checked = -1;
        assert(scm_arm() && !scm_scan_on && !scm_hud.on && !strcmp(scm_hud.why, "needs_scan"));
        scm_stop();
        assert(!scm_hud_install() && !strcmp(scm_hud.why, "pins") && !scm_hud.installed);
        {
            char status[512];
            scm_hud.why = "-";
            assert(scm_status(status, sizeof(status)) > 0 &&
                   strstr(status, " hud=0/0/0/0:0:0/0/0 hud_why=-"));
        }
        scm_hud.wanted = 0;
        scm_why = "-";
        scm_scan_why = "-";
        scm_hud.why = "-";
        scm_pins_checked = pins_was;
        scm_scan_pins_checked = scan_pins_was;
        uirep_families = families_was;
        uirep_armed = uirep_was;
        pnat_armed = pnat_was;
        pnat_mode = mode_was;
        stats.issued = issued_was;
        ui_thread = ui_was;
        stats.active = active_was;
    }
}
static void test_scm_hud_setup(unsigned char saved_vt[SCM_HUD_KINDS][8]) {
    void (*const handlers[SCM_HUD_KINDS])(void *, void *, double, void *,
                                          void *) = {test_scm_hud_h0, test_scm_hud_h1, test_scm_hud_h2};
    pnat_base = image;
    pslot_p1 = test_scm_p1;
    memset(test_scm_p1, 0, sizeof(test_scm_p1));
    memset(test_scm_p2, 0, sizeof(test_scm_p2));
    {
        const uint64_t id = 0x7001;
        memcpy(test_scm_p1 + 8, &id, 8);
    }
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        unsigned char *const vt = X4B(pnat_base, scm_hud_kind[i].ui);
        void *h = (void *)handlers[i];
        memcpy(saved_vt[i], vt + scm_hud_kind[i].handler, 8);
        memcpy(vt + scm_hud_kind[i].handler, &h, 8);
        test_scm_hud_ui[i] = (void *)vt;
        test_scm_hud_other[i] = (void *)test_scm_hud_other_vtable;
        /* X4's own player holds a HUD listener and another (an MD cue's) for each class: the vector
         * holds the listeners' addresses, each listener's first word is its vtable */
        test_scm_hud_vector[i][0] = (void *)&test_scm_hud_other[i];
        test_scm_hud_vector[i][1] = (void *)&test_scm_hud_ui[i];
        void *begin = &test_scm_hud_vector[i][0], *end = &test_scm_hud_vector[i][2];
        memset(test_scm_hud_entry[i], 0, sizeof(test_scm_hud_entry[i]));
        memcpy(test_scm_hud_entry[i] + 8, &begin, 8);
        memcpy(test_scm_hud_entry[i] + 0x10, &end, 8);
        scm_hud.original[i] = test_scm_hud_original;
    }
    scm_hud.lookup = test_scm_hud_lookup;
    scm_hud.on = 1;
    scm_hud.target = NULL;
    scm_hud.finished_player = NULL;
    scm_hud.kept = scm_hud.presented = scm_hud.faults = 0;
    memset((void *)scm_hud.delivered, 0, sizeof(scm_hud.delivered));
    memset(test_scm_hud_calls, 0, sizeof(test_scm_hud_calls));
    test_scm_hud_passed = 0;
}
static void test_scan_mode_hud(void) {
    unsigned char *base_was = pnat_base, *p1_was = pslot_p1;
    const unsigned capture_was = pstk_capture_slot;
    const pslot_slot saved[] = {pslots[2], pslots[3], pslots[PILOT_SLOTS]};
    unsigned char saved_vt[SCM_HUD_KINDS][8];
    unsigned char ship_a[0x40], ship_b[0x40], target_a[0x40], target_b[0x40];
    test_scm_hud_setup(saved_vt);
    test_scm_case_dispatch();
    test_scm_case_edges(ship_a, ship_b, target_a, target_b);
    test_scm_case_frame(ship_a);
    test_scm_case_scope(target_a, target_b, saved);
    test_scm_case_levels(target_a, saved);
    test_scm_case_fault(ship_a, target_a);
    test_scm_case_arm();
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        memcpy(X4B(pnat_base, scm_hud_kind[i].ui) + scm_hud_kind[i].handler, saved_vt[i], 8);
        scm_hud.original[i] = NULL;
    }
    scm_hud.on = 0;
    scm_hud.lookup = NULL;
    scm_hud.target = NULL;
    scm_hud.finished_player = NULL;
    scm_hud.kept = scm_hud.presented = scm_hud.faults = 0;
    memset((void *)scm_hud.delivered, 0, sizeof(scm_hud.delivered));
    pslots[2] = saved[0];
    pslots[3] = saved[1];
    pslots[PILOT_SLOTS] = saved[2];
    pstk_capture_slot = capture_was;
    pslot_p1 = p1_was;
    pnat_base = base_was;
    printf("scan on its own screen: player 1's scan kept from a HUD on clients of slots 2, "
           "3, 8; the own slot's start, finish, abort "
           "to its HUD listeners only; the presentation's target and progress; the switch, "
           "the pins PASS\n");
}
static void test_scm_hud_native(void) {
    /* The scan on its own player's screen: the three event classes (their type, their dispatch in
     * slot +0x10, pinned, which calls the listener's typed handler at the HUD listener's slot),
     * the HUD listeners' handlers, X4's lookup, and the two HUD questions reading the player's
     * +0x8a668 / +0x8a678. */
    {
        for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
            uint64_t v = 0;
            const unsigned char *at = NULL;
            uint32_t type = 0, slot = 0;
            assert(hash_ok(X4P(scm_hud_kind[i].dispatch), SCM_HUD_DISPATCH_SIZE, scm_hud_kind[i].sha));
            memcpy(&v, X4P(scm_hud_kind[i].event + SCM_HUD_DISPATCH_SLOT), 8);
            assert(v == (uint64_t)(uintptr_t)image + x4_rva(scm_hud_kind[i].dispatch));
            memcpy(&v, X4P(scm_hud_kind[i].event + 8u), 8);
            at = image + (size_t)(v - (uint64_t)(uintptr_t)image);
            memcpy(&type, at + 1, 4);
            assert(at[0] == 0xb8 && at[5] == 0xc3 && type == scm_hud_kind[i].type);
            at = X4P(scm_hud_kind[i].dispatch);
            memcpy(&slot, at + 0x3f, 4);
            assert(at[0x3c] == 0x4c && at[0x3d] == 0x8b && at[0x3e] == 0xb0 &&
                   slot == scm_hud_kind[i].handler);
            memcpy(&v, X4P(scm_hud_kind[i].ui + scm_hud_kind[i].handler), 8);
            assert(v == (uint64_t)(uintptr_t)image + x4_rva(i == SCM_HUD_STARTED ? 0xaf5750u : 0xaf50e0u));
        }
        assert(hash_ok(X4P(PVEHK_FWD_LOOKUP), PVEHK_FWD_LOOKUP_SIZE, PVEHK_FWD_LOOKUP_SHA));
        /* the discovered level's getter: pinned, its first instruction alone in the jump's 5 bytes,
         * the player's tree at +0x13000 */
        assert(hash_ok(X4P(SCM_LEVEL_GET), SCM_LEVEL_GET_SIZE, SCM_LEVEL_GET_SHA) &&
               !memcmp(X4P(SCM_LEVEL_GET), scm_level_head, sizeof(scm_level_head)));
        assert(X4P(SCM_LEVEL_GET)[5] == 0x57 &&
               !memcmp(X4P(SCM_LEVEL_GET) + 0x3e, "\x4c\x8d\x87\x00\x30\x01\x00", 7));
        const unsigned char *at = X4P(0xb091a0u);
        assert(at[0x23] == 0x48 && at[0x24] == 0x8b && at[0x25] == 0x80 &&
               !memcmp(at + 0x26, "\x68\xa6\x08\x00", 4));
        at = X4P(0xafeab0u);
        assert(at[0x34] == 0xf3 && at[0x37] == 0x80 && !memcmp(at + 0x38, "\x78\xa6\x08\x00", 4));
    }
}
