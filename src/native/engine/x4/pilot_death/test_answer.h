/* A story may have started listening on player 1 before the place tree went to player 2.
 * Its player condition hears the answer once. Other slots and other event kinds stay isolated. */
{
    static void *answer_event[8];
    void *type_was = NULL;
    const LONG64 owned = pvehk_forward_owned, answers = pvehk_forward_answers;
    memcpy(&type_was, X4P(PVEHK_FWD_ANSWER_EVENT) + 8, 8);
    {
        void *fn = (void *)test_pdl_type;
        memcpy(X4P(PVEHK_FWD_ANSWER_EVENT) + 8, &fn, 8);
    }
    answer_event[0] = X4P(PVEHK_FWD_ANSWER_EVENT);
    test_pdl.owner = 0;
    test_pdl_calls = 0;
    pvehk_deliver_forward(2, answer_event, 1.0);
    assert(test_pdl_calls == 1 && test_pdl_sources[0] == p2 && pvehk_forward_answers == answers);
    test_pdl.owner = 2;
    test_pdl_calls = 0;
    pvehk_deliver_forward(2, answer_event, 1.0);
    assert(test_pdl_calls == 1 && test_pdl_sources[0] == p2);
    assert(pvehk_forward_answers == answers + 1 && pvehk_forward_owned == owned);
    for (unsigned other_slot = 1; other_slot <= 3; other_slot += 2) {
        test_pdl.owner = other_slot;
        test_pdl_calls = 0;
        pvehk_deliver_forward(2, answer_event, 1.0);
        assert(test_pdl_calls == 0);
    }
    assert(pvehk_forward_owned == owned + 2);
    test_pdl.owner = 2;
    test_pdl_calls = 0;
    pvehk_deliver_forward(2, event, 1.0);
    assert(test_pdl_calls == 0 && pvehk_forward_owned == owned + 3);
    assert(pvehk_forward_answers == answers + 1);
    test_pdl.owner = 0;
    memcpy(X4P(PVEHK_FWD_ANSWER_EVENT) + 8, &type_was, 8);
    test_pdl_calls = 4;
    InterlockedExchange64(&pvehk_forward_owned, owned);
    InterlockedExchange64(&pvehk_forward_answers, answers);
}
