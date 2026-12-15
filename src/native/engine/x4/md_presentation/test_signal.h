/* What a player's own frame signals (live H1, 11 Dec: md.Story_Hyperion's Ch1_CreateOffer, signalled by
 * player 2's call, showed its MISSION OFFERS help on player 1's screen): the signalled static cue's next
 * frame outside every scope presents for that player (slots 1, 2, 3, 8), runs as before (no scope, no
 * claim); signal_cue_instantly, a cue somebody owns, a cue that does not wait, a frame nobody owns, a
 * stale note: nothing. */
static unsigned char *test_mdps_cue;
static unsigned test_mdps_ran;
static unsigned char *test_mdps_target(void *action, void *frame) {
    (void)action;
    (void)frame;
    return test_mdps_cue;
}
static void test_mdps_stock(void *action, void *exec, void *frame) {
    (void)action;
    (void)exec;
    (void)frame;
    ++test_mdps_ran;
}
static void test_mdps_waiting(unsigned char *cue, uint64_t id) {
    const uintptr_t vt = (uintptr_t)X4P(SCRIPT_RNG_CUE_VT), def = (uintptr_t)cue;
    const uint32_t waiting = MPP_STATE_WAITING;
    memset(cue, 0, 0x200);
    memcpy(cue, &vt, 8);
    memcpy(cue + CUE_PATH_DEF, &def, 8);
    memcpy(cue + MPP_CUE_ID, &id, 8);
    memcpy(cue + MPP_CUE_STATE, &waiting, 4);
}

static void test_mdps_delivery(unsigned char *cue, unsigned char *action) {
    static const unsigned slots[4] = {1u, 2u, 3u, 8u};
    for (unsigned s = 0; s < 4; s++) {
        const unsigned k = slots[s];
        /* the signal, in an owned frame of slot k (slot 1's: no scope) */
        if (k == 1) {
            pstk_scope_slot = 0;
            mpp_depth1 = 1;
        } else {
            pstk_scope_slot = k;
            mpp_depth = 1;
        }
        mdp_signal_execute(action, NULL, NULL);
        assert(test_mdps_ran == s + 1 && mdp_signal_count == 1 && mdp_signal_noted == s + 1);
        pstk_scope_slot = 0;
        mpp_depth = 0;
        mpp_depth1 = 0;
        /* its frame, outside every scope, a tick later: presents for slot k, runs where it ran (no scope,
         * nothing claimed) */
        stats.issued = 501 + s * 10;
        const unsigned c = mpp_frame_enter(cue);
        assert((c & MPP_FRAME_SHOWN) && !(c & 0xffu) && mpp_show_slot() == k && !pstk_scope_slot &&
               !mpp_slot_of(cue) && !mdp_signal_count);
        stats.slot = k;
        assert(!mdp_foreign());
        stats.slot = k % 8u + 1u;
        assert(mdp_foreign());
        stats.slot = 1;
        /* the owner's client only */
        mpp_frame_leave(c);
        assert(!mpp_show_slot() && !mpp_shown_depth && mdp_signal_shown == s + 1);
        {
            const unsigned again = mpp_frame_enter(cue);
            assert(!(again & MPP_FRAME_SHOWN));
            mpp_frame_leave(again);
        }
        /* taken once */
        stats.issued = 500 + (s + 1) * 10;
    }
}

static void test_mdps_refusals(unsigned char *cue, unsigned char *action, uint64_t id) {
    const uint32_t waiting = MPP_STATE_WAITING, active = MPP_STATE_ACTIVE;
    uint32_t kind;
    /* not noted: nobody's frame; signal_cue_instantly; a cue that does not wait; a cue somebody owns;
     * another thread */
    pstk_scope_slot = 0;
    mdp_signal_execute(action, NULL, NULL);
    pstk_scope_slot = 2;
    mpp_depth = 1;
    kind = 0x957u;
    memcpy(action + 8, &kind, 4);
    mdp_signal_execute(action, NULL, NULL);
    kind = MDP_SIGNAL_KIND;
    memcpy(action + 8, &kind, 4);
    memcpy(cue + MPP_CUE_STATE, &active, 4);
    mdp_signal_execute(action, NULL, NULL);
    memcpy(cue + MPP_CUE_STATE, &waiting, 4);
    assert(mpp_claim_id(3, id));
    mdp_signal_execute(action, NULL, NULL);
    mpp_count = 0;
    ui_thread = GetCurrentThreadId() + 1;
    mdp_signal_execute(action, NULL, NULL);
    ui_thread = GetCurrentThreadId();
    assert(test_mdps_ran == 9 && !mdp_signal_count && mdp_signal_noted == 4);
    /* X4's action ran every time */
}

static void test_mdps_expiration(unsigned char *cue, unsigned char *other, unsigned char *action) {
    /* a stale note names nobody; another cue's frame does not take it; inside a scope it is not taken */
    mdp_signal_execute(action, NULL, NULL);
    pstk_scope_slot = 0;
    mpp_depth = 0;
    assert(mdp_signal_count == 1);
    {
        unsigned c = mpp_frame_enter(other);
        assert(!(c & MPP_FRAME_SHOWN) && mdp_signal_count == 1);
        mpp_frame_leave(c);
        pstk_scope_slot = 3;
        c = mpp_frame_enter(cue);
        assert(!(c & MPP_FRAME_SHOWN) && mdp_signal_count == 1);
        mpp_frame_leave(c);
        pstk_scope_slot = 0;
        stats.issued += MDP_SIGNAL_TICKS + 1u;
        c = mpp_frame_enter(cue);
        assert(!(c & MPP_FRAME_SHOWN) && !mdp_signal_count);
        mpp_frame_leave(c);
    }
}

static void test_mdps_capacity(unsigned char *cue, unsigned char *action, uint64_t id) {
    /* sixteen notes at most: the oldest goes */
    pstk_scope_slot = 2;
    mpp_depth = 1;
    for (unsigned i = 0; i < MDP_SIGNALS + 1; i++) {
        const uint64_t many = 0x7c0000 + i;
        memcpy(cue + MPP_CUE_ID, &many, 8);
        mdp_signal_execute(action, NULL, NULL);
    }
    assert(mdp_signal_count == MDP_SIGNALS && !mdp_signal_shift(0x7c0000, stats.issued) &&
           mdp_signal_shift(0x7c0001, stats.issued) == 2);
    memcpy(cue + MPP_CUE_ID, &id, 8);
    {
        char status[512];
        assert(mdp_status(status, sizeof(status)) > 0 && strstr(status, " signals=0/"));
    }
}

static void test_md_signal_carry(void) {
    _Alignas(16) static unsigned char cue[0x200], other[0x200], action[0x40];
    const uint64_t id = 0x7b0001;
    const uint32_t kind = MDP_SIGNAL_KIND;
    const uint64_t issued_was = stats.issued;
    const DWORD ui_was = ui_thread;
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    const unsigned scope_was = pstk_scope_slot, depth_was = mpp_depth, depth1_was = mpp_depth1,
                   count_was = mpp_count, first_was = mpp_first_count;
    const int armed_was = mdp_armed, mpp_armed_was = mpp_armed;
    script_rng_frame *const current_was = script_rng_current;
    script_rng_current = NULL;
    test_mdps_waiting(cue, id);
    test_mdps_waiting(other, 0x7b0002);
    memset(action, 0, sizeof(action));
    memcpy(action + 8, &kind, 4);
    mdp_armed = 1;
    mpp_armed = 1;
    mpp_count = 0;
    mpp_first_count = 0;
    stats.active = 1;
    stats.issued = 500;
    ui_thread = GetCurrentThreadId();
    mdp_signal_original = test_mdps_stock;
    mdp_signal_target_test = test_mdps_target;
    test_mdps_cue = cue;
    test_mdps_ran = 0;
    mdp_signal_count = 0;
    mdp_signal_noted = mdp_signal_shown = 0;
    mpp_shown_depth = mpp_shown_slot = 0;
    test_mdps_delivery(cue, action);
    test_mdps_refusals(cue, action, id);
    test_mdps_expiration(cue, other, action);
    test_mdps_capacity(cue, action, id);
    /* the zero image: not installed */
    mdp_signal_count = 0;
    mdp_signal_noted = mdp_signal_shown = 0;
    mdp_signal_target_test = NULL;
    mdp_signal_original = NULL;
    mdp_armed = armed_was;
    mpp_armed = mpp_armed_was;
    mpp_count = count_was;
    mpp_first_count = first_was;
    pstk_scope_slot = scope_was;
    mpp_depth = depth_was;
    mpp_depth1 = depth1_was;
    script_rng_current = current_was;
    stats.issued = issued_was;
    ui_thread = ui_was;
    stats.active = active_was;
    stats.slot = slot_was;
    printf("md presentation: what an owned frame signals presents for its "
           "player (slots 1, 2, 3, 8), runs as before; refusals PASS\n");
}
