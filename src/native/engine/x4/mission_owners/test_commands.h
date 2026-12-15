{
    unsigned char *(*const component_was)(uint64_t) = mpp_cmd_component_test;
    int (*const ship_was)(const unsigned char *) = mpp_cmd_ship_test;
    mpp_cmd_component_test = test_mpp_cmd_component;
    mpp_cmd_ship_test = test_mpp_cmd_ship;
    test_cmd.ship = ships[2];
    test_cmd.room = rooms[0];
    mpp_cmd_reset();
    mpp_ai_frames = 0;
    assert(!mpp_ai_frame_enter((uintptr_t)ctx[2]) && !mpp_present_slot() && !mpp_cmd_frames);
    /* nobody commands it: everybody's */
    mpp_cmd_note(2, 0x9003);
    assert(!mpp_cmd_notes);
    /* a room: not a ship */
    mpp_cmd_note(2, 0x9999);
    mpp_cmd_note(0, 0x9001);
    mpp_cmd_note(9, 0x9001);
    mpp_cmd_note(2, 0);
    assert(!mpp_cmd_notes);
    /* unknown; no slot */
    mpp_armed = 0;
    mpp_cmd_note(2, 0x9001);
    assert(!mpp_cmd_notes);
    mpp_armed = 1;
    /* not armed */
    mpp_cmd_note(2, 0x9001);
    assert(mpp_cmd_notes == 1 && mpp_cmd_slot_of_object((uintptr_t)ships[2]) == 2 &&
           !mpp_cmd_slot_of_object((uintptr_t)ships[0]));
    {
        const unsigned depth = mpp_depth, c = mpp_ai_frame_enter((uintptr_t)ctx[2]);
        assert(c == (MPP_FRAME_CMD_SHOW | (2u << MPP_FRAME_AI_SHOW_SHIFT)) && mpp_cmd_frames == 1 &&
               !pstk_scope_slot && mpp_depth == depth && !mpp_ai_entered);
        assert(mpp_present_slot() == 2 && !mpp_show_slot() && mpp_cmd_show_depth[2] == 1 &&
               !mpp_ai_show_depth[2]);
        pstk_scope_slot = 3;
        assert(!mpp_present_slot());
        pstk_scope_slot = 0;
        /* another slot's scope inside it: not shown so */
        mpp_frame_leave(c);
        assert(!mpp_present_slot() && !mpp_cmd_show_depth[2]);
    }
    pstk_scope_slot = 2;
    assert(!mpp_ai_frame_enter((uintptr_t)ctx[2]) && mpp_cmd_frames == 1);
    pstk_scope_slot = 0;
    /* inside a scope: no */
    {
        const DWORD t = ui_thread;
        ui_thread = t + 1;
        assert(!mpp_ai_frame_enter((uintptr_t)ctx[2]));
        ui_thread = t;
    }
    /* another thread */
    mpp_cmd_note(3, 0x9001);
    assert(mpp_cmd_notes == 2 && mpp_cmd_slot_of_object((uintptr_t)ships[2]) == 3);
    /* noted again: the newer slot */
    {
        const unsigned c = mpp_ai_frame_enter((uintptr_t)ctx[2]);
        assert(c == (MPP_FRAME_CMD_SHOW | (3u << MPP_FRAME_AI_SHOW_SHIFT)) && mpp_present_slot() == 3);
        mpp_frame_leave(c);
    }
    test_cmd.ship = ships[1];
    assert(!mpp_cmd_slot_of_object((uintptr_t)ships[2]) && !mpp_ai_frame_enter((uintptr_t)ctx[2]));
    /* the ID names another component now */
    test_cmd.ship = ships[2];
    for (unsigned i = 0; i < MPP_CMD_MAX; i++) {
        mpp_cmd_note(1, 0x9001);
    }
    assert(mpp_cmd_slot_of_object((uintptr_t)ships[2]) == 1);
    /* one row per ship */
    {
        char text[2048];
        assert(mpp_status(text, sizeof(text)) > 0 && strstr(text, " cmd=66/2"));
    }
    mpp_cmd_reset();
    assert(!mpp_cmd_slot_of_object((uintptr_t)ships[2]) && !mpp_cmd_notes);
    mpp_cmd_component_test = component_was;
    mpp_cmd_ship_test = ship_was;
    mpp_ai_frames = 0;
}
