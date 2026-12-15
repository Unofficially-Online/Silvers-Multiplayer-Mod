{
    mdv_t *q = NULL;
    const unsigned slots[3] = {2u, 3u, 8u};
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].seq == 4) {
            q = &mdv[i];
        }
    }
    assert(q && q->answered && !q->scope && test_mdv_raised_scope == 0);
    /* asked in nobody's frame: raised outside every scope */
    /* The person the question is about (the interaction's first parameter, a component's script value):
     * what the Lua core looks up among the offers after the answer; a text or no question: 0. */
    {
        static unsigned char value[16];
        const uint32_t component = MPP_VALUE_COMPONENT, text = 0x54u;
        const uint64_t actor = 0x123456789ull;
        unsigned char *v = value;
        memset(value, 0, sizeof(value));
        assert(!mdv_question_actor(4));
        /* no value yet */
        memcpy(ask + 0x10, &v, 8);
        memcpy(value, &component, 4);
        memcpy(value + 8, &actor, 8);
        assert(mdv_question_actor(4) == actor && !mdv_question_actor(3) && !mdv_question_actor(0));
        memcpy(value, &text, 4);
        assert(!mdv_question_actor(4));
        memcpy(value, &component, 4);
        stats.active = 0;
        assert(!mdv_question_actor(4));
        stats.active = 1;
    }
    mdv_scope_enter_test = test_mdv_scope_enter;
    mdv_scope_leave_test = test_mdv_scope_leave;
    for (unsigned s = 0; s < 3; s++) {
        const unsigned raised = test_mdv_raised, calls = test_mdv_scope_calls;
        q->answered = 0;
        q->scope = (unsigned char)slots[s];
        assert(mdv_answer_as(4, slots[s]) == 1 && test_mdv_raised == raised + 1 &&
               test_mdv_raised_scope == slots[s] && tmdv.raised_id == 0x5001);
        assert(!pstk_scope_slot && test_mdv_scope_calls == calls + 2 && q->answered);
        assert(!mdv_answer_as(4, slots[s]) && test_mdv_raised == raised + 1);
        /* answered once */
    }
    assert(mdv_answers_scoped == 3 && mdv_answers == 4 && !mdv_answers_foreign);
    q->answered = 0;
    q->scope = 3;
    test_mdv_scope_refuse = 1;
    {
        const unsigned raised = test_mdv_raised;
        assert(mdv_answer_as(4, 3) == -1 && test_mdv_raised == raised && !q->answered &&
               mdv_answers_refused == 1 && !pstk_scope_slot);
    }
    test_mdv_scope_refuse = 0;
    {
        const unsigned raised = test_mdv_raised, calls = test_mdv_scope_calls;
        /* asked outside every scope: slot 1's and slot 2's answer alike */
        q->answered = 0;
        q->scope = 0;
        assert(mdv_answer_as(4, 1) == 1 && test_mdv_raised == raised + 1 && test_mdv_raised_scope == 0 &&
               test_mdv_scope_calls == calls);
        q->answered = 0;
        assert(mdv_answer_as(4, 2) == 1 && test_mdv_raised == raised + 2 && test_mdv_raised_scope == 0 &&
               test_mdv_scope_calls == calls && mdv_answers_scoped == 3);
    }
    q->answered = 0;
    q->scope = 3;
    assert(mdv_answer_as(4, 2) == 1 && test_mdv_raised_scope == 3 && mdv_answers_foreign == 1);
    /* the asker's scope */
    {
        char status[400];
        assert(mdv_status(status, sizeof(status)) > 0 && strstr(status, " answers=7/"));
    }
    q->scope = 0;
    mdv_scope_enter_test = NULL;
    mdv_scope_leave_test = NULL;
}
