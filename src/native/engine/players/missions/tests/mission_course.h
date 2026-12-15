{
    uintptr_t was[2];
    memcpy(was, manager + UIMIS_MISSIONS, 16);
    const uintptr_t three[2] = {(uintptr_t)list, (uintptr_t)list + 3 * UIMIS_MISSION_SIZE};
    const uintptr_t two[2] = {(uintptr_t)list, (uintptr_t)list + 2 * UIMIS_MISSION_SIZE};
    for (unsigned i = 0; i < 3; i++) {
        const uint64_t id = 82u + i;
        memcpy(list + i * UIMIS_MISSION_SIZE, &id, 8);
    }
    memcpy(manager + UIMIS_MISSIONS, three, 16);
    const DWORD ui_was = ui_thread;
    script_rng_frame *const current_was = script_rng_current;
    const unsigned scope_was = pstk_scope_slot;
    static script_rng_frame guidance;
    memset(&guidance, 0, sizeof(guidance));
    guidance.id.kind = SCRIPT_RNG_MD;
    strcpy(guidance.id.name, "Guidance.EndGuidance");
    ui_thread = GetCurrentThreadId();
    script_rng_current = NULL;
    pstk_scope_slot = 0;
    pres_open = 0;
    mpp_active_open = 0;
    mpp_a1_open = 0;
    mpp_local_slot_test = tmo_local;
    mpp_mission_owner_test = tmo_course_owner;
    mpp_course_test = tmo_course;
    mpp_active_own_test = NULL;
    memset(mpp_active, 0, sizeof(mpp_active));
    memset(mpp_course, 0, sizeof(mpp_course));
    memset(mpp_course_base, 0, sizeof(mpp_course_base));
    mpp_active_courses = 0;
    mpp_active_refused = mpp_active_repaired = 0;
    assert(mpp_is_course(84) && !mpp_is_course(83) && !mpp_is_course(0));
    /* the continue's first frame, client 1, the saver's course is X4's active mission; the simulation has
     * none, the course is client 1's display */
    tmo_local_slot = 1;
    mpp_a1_known = 0;
    mpp_a1_left = 0;
    TMO_SET(84, 2);
    unsigned c = mpp_a1_enter(1);
    assert(c == MPP_FRAME_A1 && mpp_a1_known && !mpp_active[1] && TMO_ACTIVE(0, 0));
    mpp_a1_leave();
    assert(!mpp_active[1] && mpp_course[1] == 84 && !mpp_course_base[1] && TMO_ACTIVE(84, 2) &&
           mpp_a1_left == 84);
    /* EndGuidance on client 1 alone: the course leaves the vector, X4's value none; slot 1's simulation
     * stays none */
    script_rng_current = &guidance;
    c = mpp_a1_enter(1);
    assert(c && mpp_a1_guidance && TMO_ACTIVE(84, 2));
    memcpy(manager + UIMIS_MISSIONS, two, 16);
    TMO_SET(0, 0);
    mpp_a1_leave();
    assert(!mpp_active[1] && !mpp_course[1] && TMO_ACTIVE(0, 0));
    /* GenericMissions on player 1's sector change: the frame runs on none */
    script_rng_current = NULL;
    c = mpp_a1_enter(1);
    assert(c && TMO_ACTIVE(0, 0));
    mpp_a1_leave();
    assert(!mpp_active[1] && TMO_ACTIVE(0, 0));
    /* client 2, the same first frame learns none, the course is no display there; it never ends there,
     * and slot 1's frames run on none all the same */
    memcpy(manager + UIMIS_MISSIONS, three, 16);
    tmo_local_slot = 2;
    mpp_a1_known = 0;
    mpp_a1_left = 0;
    mpp_course[1] = 0;
    TMO_SET(84, 2);
    c = mpp_a1_enter(1);
    assert(c && !mpp_active[1] && TMO_ACTIVE(0, 0));
    mpp_a1_leave();
    assert(!mpp_active[1] && !mpp_course[1] && TMO_ACTIVE(0, 0));
    c = mpp_a1_enter(1);
    assert(c && TMO_ACTIVE(0, 0));
    mpp_a1_leave();
    assert(!mpp_active[1] && TMO_ACTIVE(0, 0));
    /* a frame leaves the course as X4's active mission (its list's next one): slot 1 keeps 83 while it
     * is a mission */
    tmo_local_slot = 1;
    mpp_active[1] = 83;
    mpp_a1_left = 83;
    TMO_SET(83, 1);
    c = mpp_a1_enter(1);
    assert(c && TMO_ACTIVE(83, 1));
    TMO_SET(84, 2);
    mpp_a1_leave();
    assert(mpp_active[1] == 83 && TMO_ACTIVE(83, 1));
    /* slot 2's simulation scope alike: its own 82 stays */
    mpp_active[2] = 82;
    mpp_active_enter(2, 0);
    assert(mpp_active_open == 2 && TMO_ACTIVE(82, 0));
    TMO_SET(84, 2);
    mpp_active_leave(2, 1);
    assert(mpp_active[2] == 82 && TMO_ACTIVE(83, 1) && !mpp_active_refused);
    /* a continue's mpp_active_set of the course: none for the simulation on every client, client k's
     * display */
    assert(mpp_active_set(1, 84) && !mpp_active[1] && mpp_course[1] == 84 && TMO_ACTIVE(84, 2) &&
           mpp_a1_left == 84);
    tmo_local_slot = 2;
    mpp_course[1] = 0;
    assert(mpp_active_set(1, 84) && !mpp_active[1] && !mpp_course[1] && TMO_ACTIVE(0, 0));
    assert(mpp_active_set(2, 84) && !mpp_active[2] && mpp_course[2] == 84 && !mpp_course_base[2]);
    /* the continue's repair before player 1's first frame: "1:54" on both clients, none for the simulation */
    {
        char out[64];
        mpp_a1_known = 0;
        mpp_active[2] = 0;
        TMO_SET(84, 2);
        assert(mpp_active_repair(out, sizeof(out)) > 0 && !strcmp(out, "1:54") && mpp_a1_known &&
               !mpp_active[1] && TMO_ACTIVE(0, 0));
        tmo_local_slot = 1;
        mpp_a1_known = 0;
        mpp_course[1] = 0;
        TMO_SET(84, 2);
        assert(mpp_active_repair(out, sizeof(out)) > 0 && !strcmp(out, "1:54") && !mpp_active[1] &&
               mpp_course[1] == 84 && TMO_ACTIVE(84, 2));
        assert(mpp_active_repaired == 2);
    }
    {
        char text[4096];
        assert(mpp_status(text, sizeof(text)) > 0 && strstr(text, " courses=9"));
    }
    mpp_course_test = NULL;
    mpp_mission_owner_test = NULL;
    mpp_local_slot_test = NULL;
    tmo_local_slot = 1;
    ui_thread = ui_was;
    script_rng_current = current_was;
    pstk_scope_slot = scope_was;
    mpp_active_open = 0;
    memset(mpp_active, 0, sizeof(mpp_active));
    memset(mpp_course, 0, sizeof(mpp_course));
    memset(mpp_course_base, 0, sizeof(mpp_course_base));
    mpp_a1_known = 0;
    mpp_a1_left = 0;
    mpp_active_courses = 0;
    mpp_active_refused = mpp_active_repaired = 0;
    memcpy(manager + UIMIS_MISSIONS, was, 16);
    TMO_SET(82, 0);
}
