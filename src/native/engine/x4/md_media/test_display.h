{
    script_rng_frame frame;
    memset(&frame, 0, sizeof(frame));
    script_rng_frame *const current_was = script_rng_current;
    const LONG64 scope0 = mdv_present_scope, world0 = mdv_present_world, cmd0 = mdv_present_cmd;
    frame.id.kind = SCRIPT_RNG_MD;
    script_rng_current = &frame;
    stats.slot = 2;
    test_mdv_target_hidden = 0;
    tmdv.next_scene = 4;
    test_mdv_plant(4, 0x4c, 0.0f, 0);
    tmdv.make_next = 5;
    mdv_action(NULL, NULL, NULL);
    assert(test_mdv_target_hidden && mdv_present_world == world0 + 1);
    /* client 2: the hidden texture */
    {
        unsigned at = MDV_MAX;
        for (unsigned i = 0; i < MDV_MAX; i++) {
            if (mdv[i].used && mdv[i].id == 0x4c) {
                at = i;
            }
        }
        assert(at < MDV_MAX && !mdv[at].owner && mdv[at].show == 1);
    }
    assert(mdv_ui_note(0x4c, 0) == 3);
    stats.slot = 1;
    assert(mdv_ui_note(0x4c, 0) == 1 && mdv_ui_cutscene(test_mdv_desc[4]) == 0x704);
    {
        int id = 0x4c;
        test_mdv_remove(test_mdv_notes, &id);
    }
    (void)mdv_frame();
    stats.slot = 1;
    tmdv.next_scene = 4;
    test_mdv_plant(4, 0x4d, 0.0f, 0);
    mdv_action(NULL, NULL, NULL);
    assert(!test_mdv_target_hidden && mdv_ui_note(0x4d, 0) == 1);
    /* client 1: the monitor's target */
    {
        int id = 0x4d;
        test_mdv_remove(test_mdv_notes, &id);
    }
    (void)mdv_frame();
    /* in slot 2's scope, no cue of slot 2's: slot 2's to see (client 1 the hidden texture); the owner
     * stays 0 */
    pstk_scope_slot = 2;
    tmdv.next_scene = 4;
    test_mdv_plant(4, 0x4e, 0.0f, 0);
    mdv_action(NULL, NULL, NULL);
    pstk_scope_slot = 0;
    assert(test_mdv_target_hidden && mdv_present_scope == scope0 + 1 && mdv_ui_note(0x4e, 0) == 3);
    {
        unsigned at = MDV_MAX;
        for (unsigned i = 0; i < MDV_MAX; i++) {
            if (mdv[i].used && mdv[i].id == 0x4e) {
                at = i;
            }
        }
        assert(at < MDV_MAX && !mdv[at].owner && mdv[at].show == 2 && mdv[at].scope == 2);
    }
    stats.slot = 2;
    assert(mdv_ui_note(0x4e, 0) == 1);
    stats.slot = 1;
    {
        int id = 0x4e;
        test_mdv_remove(test_mdv_notes, &id);
    }
    (void)mdv_frame();
    /* An unscoped pilot hails the canonical player. A scope or command takes precedence. */
    {
        const LONG64 ai0 = mdv_present_ai;
        frame.id.kind = SCRIPT_RNG_AI;
        tmdv.next_scene = 4;
        test_mdv_plant(4, 0x4f, 0.0f, 0);
        mdv_action(NULL, NULL, NULL);
        assert(!test_mdv_target_hidden && mdv_ui_note(0x4f, 0) == 1 && mdv_present_ai == ai0 + 1);
        {
            unsigned at = MDV_MAX;
            for (unsigned i = 0; i < MDV_MAX; i++) {
                if (mdv[i].used && mdv[i].id == 0x4f) {
                    at = i;
                }
            }
            assert(at < MDV_MAX && !mdv[at].owner && mdv[at].show == 1 && !mdv[at].scope);
        }
        stats.slot = 2;
        assert(mdv_ui_note(0x4f, 0) == 3);
        stats.slot = 8;
        assert(mdv_ui_note(0x4f, 0) == 3);
        stats.slot = 1;
        {
            int id = 0x4f;
            test_mdv_remove(test_mdv_notes, &id);
        }
        (void)mdv_frame();
        stats.slot = 2;
        tmdv.next_scene = 4;
        test_mdv_plant(4, 0x4f, 0.0f, 0);
        mdv_action(NULL, NULL, NULL);
        /* drawn on client 2 */
        assert(test_mdv_target_hidden && mdv_present_ai == ai0 + 2);
        stats.slot = 1;
        {
            int id = 0x4f;
            test_mdv_remove(test_mdv_notes, &id);
        }
        (void)mdv_frame();
        /* in slot 3's scope (an AI frame of slot 3's deed): slot 3's, as an MD frame there */
        pstk_scope_slot = 3;
        tmdv.next_scene = 4;
        test_mdv_plant(4, 0x4f, 0.0f, 0);
        mdv_action(NULL, NULL, NULL);
        pstk_scope_slot = 0;
        assert(mdv_present_ai == ai0 + 2 && mdv_present_scope == scope0 + 2 && mdv_ui_note(0x4f, 0) == 3);
        stats.slot = 3;
        assert(mdv_ui_note(0x4f, 0) == 1);
        stats.slot = 1;
        {
            int id = 0x4f;
            test_mdv_remove(test_mdv_notes, &id);
        }
        (void)mdv_frame();
        /* no script frame at all (a conversation's picture without an owner): everybody's, as before */
        script_rng_current = NULL;
        tmdv.next_scene = 4;
        test_mdv_plant(4, 0x4f, 0.0f, 0);
        mdv_action(NULL, NULL, NULL);
        script_rng_current = &frame;
        assert(mdv_present_ai == ai0 + 2 && mdv_ui_note(0x4f, 0) == 1);
        stats.slot = 2;
        assert(mdv_ui_note(0x4f, 0) == 1);
        stats.slot = 1;
        {
            int id = 0x4f;
            test_mdv_remove(test_mdv_notes, &id);
        }
        (void)mdv_frame();
    }
    /* ...of a ship slot 2 commands (mpp_cmd_note): slot 2's to see */
    mpp_cmd_show_depth[2] = 1;
    tmdv.next_scene = 4;
    test_mdv_plant(4, 0x50, 0.0f, 0);
    mdv_action(NULL, NULL, NULL);
    mpp_cmd_show_depth[2] = 0;
    assert(test_mdv_target_hidden && mdv_present_cmd == cmd0 + 1 && mdv_ui_note(0x50, 0) == 3);
    {
        int id = 0x50;
        test_mdv_remove(test_mdv_notes, &id);
    }
    (void)mdv_frame();
    /* a cue's own owner decides first (slot 1's cue inside nothing: slot 1, not counted here) */
    frame.id.kind = SCRIPT_RNG_MD;
    mpp_depth1 = 1;
    tmdv.next_scene = 4;
    test_mdv_plant(4, 0x51, 0.0f, 0);
    mdv_action(NULL, NULL, NULL);
    mpp_depth1 = 0;
    assert(mdv_present_world == world0 + 2 && mdv_ui_note(0x51, 0) == 1);
    {
        int id = 0x51;
        test_mdv_remove(test_mdv_notes, &id);
    }
    (void)mdv_frame();
    {
        char status[400];
        assert(mdv_status(status, sizeof(status)) > 0 && strstr(status, " present=2/2/1/2"));
    }
    tmdv.make_next = 0;
    script_rng_current = current_was;
}
