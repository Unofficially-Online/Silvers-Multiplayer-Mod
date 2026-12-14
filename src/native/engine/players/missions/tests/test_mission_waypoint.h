/* player.activemissionwaypoint from each player's simulation active mission (players/missions/mission_waypoint.h): the frame rule
 * (outside a script frame, in a presentation scope, off the frame thread and before a slot's first refresh X4's own
 * record; in a script frame slot 1's, inside slot k's scope slot k's), the answer's shape (first word set, the
 * waypoint's ID at +0x120, as X4's route leaves it; none: NULL), the pass's schedule (its phase, a changed simulation mission, a mission
 * not in the manager's vector: none) and the client case of 3 Dec: X4's own record of slot 1's mission differs between
 * two clients, the answer does not. The route is a planted one (the entry's first targets word picks gate a or b). */
static unsigned char *tamw_original_record;
static LONG64 tamw_original_calls;
static void *tamw_original(void *manager) {
    (void)manager;
    ++tamw_original_calls;
    return tamw_original_record;
}
#define TAMW_GATE_A 0xa01u
#define TAMW_GATE_B 0xb02u
static LONG64 tamw_copies, tamw_routes, tamw_frees;
static void tamw_copy(void *destination, const void *source) {
    ++tamw_copies;
    memcpy(destination, source, 8);
} /* the targets' first word */
static void tamw_route(void *record) { /* 1: gate a, 2: gate b */
    uint64_t which = 0;
    memcpy(&which, record, 8);
    ++tamw_routes;
    const uint64_t waypoint = which == 1   ? TAMW_GATE_A
                              : which == 2 ? TAMW_GATE_B
                                           : 0; /* X4's route keeps the waypoint's ID */
    memcpy((unsigned char *)record + AMW_RECORD_WAYPOINT, &waypoint, 8);
}
static void tamw_free(void *record) {
    (void)record;
    ++tamw_frees;
}
static void test_mission_waypoint(void) {
    static _Alignas(16) unsigned char manager[0x400], list[UIMIS_MISSION_SIZE * 2], xrecord[0x200];
    unsigned char *const base = pnat_base;
    uint64_t kept = 0, v;
    void *m = manager;
    const DWORD ui_was = ui_thread;
    script_rng_frame *const current_was = script_rng_current;
    static script_rng_frame frame;
    memset(manager, 0, sizeof(manager));
    memset(list, 0, sizeof(list));
    memset(xrecord, 0, sizeof(xrecord));
    memset(&frame, 0, sizeof(frame));
    pnat_base = image;
    memcpy(&kept, X4P(UIMIS_MISSION_MANAGER), 8);
    memcpy(X4P(UIMIS_MISSION_MANAGER), &m, 8);
    for (unsigned i = 0; i < 2; i++) {
        v = 0x61u + i;
        memcpy(list + i * UIMIS_MISSION_SIZE, &v, 8);
        v = 1u + i;
        memcpy(list + i * UIMIS_MISSION_SIZE + AMW_ENTRY_TARGETS, &v, 8);
    }
    {
        uintptr_t range[2] = {(uintptr_t)list, (uintptr_t)list + sizeof(list)};
        memcpy(manager + UIMIS_MISSIONS, range, 16);
    }
    amw_original_test = tamw_original;
    amw_copy_test = tamw_copy;
    amw_route_test = tamw_route;
    amw_free_test = tamw_free;
    const int armed_was = mpp_armed;
    mpp_armed = 1;
    amw_installed = 1;
    memset(amw_id, 0, sizeof(amw_id));
    memset(amw_mission, 0, sizeof(amw_mission));
    memset(amw_known, 0, sizeof(amw_known));
    amw_answered = amw_native = amw_none = amw_refreshes = amw_refused = 0;
    unsigned char *players_was[PILOT_SLOTS + 1];
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        players_was[k] = pslots[k].player;
        pslots[k].player = NULL;
    }
    ui_thread = GetCurrentThreadId();
    script_rng_current = NULL;
    pstk_scope_slot = 0;
    mpp_active_open = 0;
    pres_open = 0;
    mpp_a1_open = 0;
    /* X4's own record of the manager's active mission: what a client's own guidance update left there */
    {
        const uint32_t one = 1;
        const uint64_t g = TAMW_GATE_B;
        memcpy(xrecord, &one, 4);
        memcpy(xrecord + AMW_RECORD_WAYPOINT, &g, 8);
        tamw_original_record = xrecord;
    }
    /* before the first refresh, and outside a script frame: X4's record */
    assert(amw_record(manager) == xrecord && tamw_original_calls == 1 && amw_native == 1);
    script_rng_current = &frame;
    assert(amw_record(manager) == xrecord && tamw_original_calls == 2); /* slot 1 not refreshed yet */
    /* slot 1's simulation mission 0x61 (the targets of gate a), learnt by the first frame; the pass refreshes it */
    script_rng_current = NULL;
    mpp_a1_known = 1;
    mpp_active[1] = 0x61;
    amw_pass(AMW_PHASE + 1);
    assert(amw_known[1] && amw_id[1] == TAMW_GATE_A && amw_refreshes == 1 && tamw_copies == 1 &&
           tamw_routes == 1 && tamw_frees == 1);
    amw_pass(AMW_PHASE + 2);
    assert(amw_refreshes == 1); /* not its phase, nothing changed */
    amw_pass(AMW_PERIOD + AMW_PHASE);
    assert(amw_refreshes == 2 && amw_id[1] == TAMW_GATE_A); /* its phase */
    /* a script frame: the simulation's answer, whatever X4's record holds (client 1 had gate b there, client 2 gate a) */
    script_rng_current = &frame;
    {
        unsigned char *r = amw_record(manager);
        uint64_t w = 0;
        uint32_t first = 0;
        assert(r && r != xrecord && tamw_original_calls == 2);
        memcpy(&first, r, 4);
        memcpy(&w, r + AMW_RECORD_WAYPOINT, 8);
        assert(first && w == TAMW_GATE_A);
    }
    {
        const uint64_t g = TAMW_GATE_A;
        memcpy(xrecord + AMW_RECORD_WAYPOINT, &g, 8);
        unsigned char *r = amw_record(manager);
        uint64_t w = 0;
        memcpy(&w, r + AMW_RECORD_WAYPOINT, 8);
        assert(w == TAMW_GATE_A && tamw_original_calls == 2);
    }
    /* a presentation scope and another thread: X4's record */
    pres_open = 1;
    assert(amw_record(manager) == xrecord);
    pres_open = 0;
    ui_thread = GetCurrentThreadId() + 1;
    assert(amw_record(manager) == xrecord);
    ui_thread = GetCurrentThreadId();
    assert(tamw_original_calls == 4);
    /* slot 2's scope: slot 2's waypoint (refreshed here by hand: its pass needs a seated player); none yet: NULL */
    pstk_scope_slot = 2;
    assert(amw_record(manager) == xrecord); /* slot 2 not refreshed: X4's */
    amw_known[2] = 1;
    amw_id[2] = 0;
    assert(!amw_record(manager) && amw_none == 1);
    amw_id[2] = TAMW_GATE_B;
    {
        unsigned char *r = amw_record(manager);
        uint64_t w = 0;
        memcpy(&w, r + AMW_RECORD_WAYPOINT, 8);
        assert(w == TAMW_GATE_B);
    }
    pstk_scope_slot = 0;
    amw_known[2] = 0;
    amw_id[2] = 0;
    /* slot 1's simulation mission changes (an accept): refreshed at the next pass, phase or not */
    script_rng_current = NULL;
    mpp_active[1] = 0x62;
    amw_pass(AMW_PERIOD + AMW_PHASE + 1);
    assert(amw_id[1] == TAMW_GATE_B && amw_mission[1] == 0x62 && amw_refreshes == 3);
    /* a mission that is no entry of the manager's: no waypoint (and no route asked) */
    mpp_active[1] = 0x99;
    amw_pass(AMW_PERIOD + AMW_PHASE + 2);
    assert(!amw_id[1] && amw_known[1] && tamw_routes == 3);
    script_rng_current = &frame;
    assert(!amw_record(manager));
    /* the pass waits inside a scope, an a1 frame or a presentation, and off the frame thread */
    script_rng_current = NULL;
    mpp_active[1] = 0x61;
    pstk_scope_slot = 2;
    amw_pass(2 * AMW_PERIOD + AMW_PHASE);
    assert(!amw_id[1]);
    pstk_scope_slot = 0;
    mpp_a1_open = 1;
    amw_pass(2 * AMW_PERIOD + AMW_PHASE);
    assert(!amw_id[1]);
    mpp_a1_open = 0;
    pres_open = 1;
    amw_pass(2 * AMW_PERIOD + AMW_PHASE);
    assert(!amw_id[1]);
    pres_open = 0;
    amw_pass(2 * AMW_PERIOD + AMW_PHASE);
    assert(amw_id[1] == TAMW_GATE_A);
    {
        char text[160];
        assert(amw_status(text, sizeof(text)) > 0 && strstr(text, " waypoint=1/"));
    }
    /* not installed: X4's record always */
    amw_installed = 0;
    script_rng_current = &frame;
    assert(amw_record(manager) == xrecord);
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslots[k].player = players_was[k];
    }
    amw_original_test = NULL;
    amw_copy_test = NULL;
    amw_route_test = amw_free_test = NULL;
    memset(amw_id, 0, sizeof(amw_id));
    memset(amw_mission, 0, sizeof(amw_mission));
    memset(amw_known, 0, sizeof(amw_known));
    mpp_armed = armed_was;
    mpp_a1_known = 0;
    memset(mpp_active, 0, sizeof(mpp_active));
    ui_thread = ui_was;
    script_rng_current = current_was;
    memcpy(X4P(UIMIS_MISSION_MANAGER), &kept, 8);
    pnat_base = base;
#undef TAMW_GATE_A
#undef TAMW_GATE_B
    printf("mission waypoint: the simulation's waypoint per player in script frames, X4's record elsewhere\n");
}
static void test_mission_waypoint_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    assert(amw_pins());
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("pinned native image mission waypoint verified (the property's call, the record reader, the update's steps)\n");
}
