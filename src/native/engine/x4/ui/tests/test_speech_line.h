/* Each player's own call on the line (mdv_line_enter through speech local's request hook,
 * native_gate_speech_line_picture): two owners' pictures overlap; X4's request (a stand-in
 * that notes the +0xa8 it finds) sees its own player's newest picture, slots 1, 3 and 8, the
 * same on clients 1, 3 and 8; +0xa8 is put back after it. */
static unsigned char *test_mdvl_seen;
static unsigned test_mdvl_calls;
static int test_mdvl_inside =
        -1; /* >= 0: the request starts that scene's picture itself (as mdv_begin would) */
static unsigned char test_mdvl_queue(void *data, void *lines, int priority, unsigned char interrupt,
                                     void *recipient, void *source, unsigned flags, void *text) {
    (void)data;
    (void)lines;
    (void)priority;
    (void)interrupt;
    (void)recipient;
    (void)source;
    (void)flags;
    (void)text;
    ++test_mdvl_calls;
    memcpy(&test_mdvl_seen, test_mdv_manager + 0xa8, 8);
    if (test_mdvl_inside >= 0) {
        unsigned char *p = test_mdv_scene[test_mdvl_inside];
        memcpy(test_mdv_manager + 0xa8, &p, 8);
    }
    return 1;
}
static void test_mdvl_scene(unsigned i) { /* a running cutscene in the manager's list, ID 0x700+i */
    unsigned char *scene = test_mdv_scene[i];
    const int cid = 0x700 + (int)i;
    memset(scene, 0, sizeof(test_mdv_scene[0]));
    memcpy(scene + 8, &cid, 4);
    test_mdv_link(test_mdv_node[i], scene);
}
static void test_mdvl_entry(unsigned at, unsigned i, unsigned owner, unsigned seq) {
    memset(&mdv[at], 0, sizeof(mdv[at]));
    mdv[at].used = 1;
    mdv[at].cutscene = 0x700 + (int)i;
    mdv[at].owner = owner;
    mdv[at].seq = seq;
}
static void test_mdvl_set(unsigned i) {
    unsigned char *p = test_mdv_scene[i];
    memcpy(test_mdv_manager + 0xa8, &p, 8);
}
static unsigned char *test_mdvl_now(void) {
    unsigned char *p = NULL;
    memcpy(&p, test_mdv_manager + 0xa8, 8);
    return p;
}
/* A request to speak of this scope (0: none) on speaker `data`; answers the +0xa8 X4's
 * request found. */
static unsigned char *test_mdvl_ask(unsigned char *data, unsigned scope) {
    const unsigned calls = test_mdvl_calls;
    pstk_scope_slot = scope;
    test_mdvl_seen = (unsigned char *)(uintptr_t)1;
    assert(spl_queue(data, NULL, 100, 1, NULL, NULL, 0, NULL) == 1 && test_mdvl_calls == calls + 1);
    pstk_scope_slot = 0;
    return test_mdvl_seen;
}

static void test_mdvl_setup(void) {
    {
        unsigned char *p = test_mdv_manager;
        memcpy(X4P(MDV_MANAGER), &p, 8);
    }
    memset(test_mdv_manager, 0, sizeof(test_mdv_manager));
    {
        unsigned char *sentinel = test_mdv_sentinel;
        memcpy(test_mdv_sentinel, &sentinel, 8);
        memcpy(test_mdv_sentinel + 8, &sentinel, 8);
        memcpy(test_mdv_manager + 0x30, &sentinel, 8);
        test_mdv_manager[0xa0] = 1;
    }
    memset(mdv, 0, sizeof(mdv));
    mdv_base = image;
    mdv_armed = 1;
    mdv_line_swaps = mdv_line_kept = 0;
    ui_thread = GetCurrentThreadId();
    stats.active = 1;
    stats.issued = 0;
    mpp_depth = 0;
    mpp_depth1 = 0;
    spl_armed = 1;
    spl_queue_original = test_mdvl_queue;
    memset(spl_speakers, 0, sizeof(spl_speakers));
    spl_speaker_next = 0;
    spl_request_data = NULL;
    spl_request_owner = 0;
}

static void test_mdvl_active(unsigned char *speaker1, unsigned char *speaker3, unsigned char *speaker8) {
    /* Player 3's call (scene 0) started first, player 1's (scene 1) after it: +0xa8 is the
     * newest, player 1's. Scene 4 is a notification cutscene the UI started itself (in the list,
     * none of ours). */
    for (unsigned i = 0; i < 5; i++) {
        test_mdvl_scene(i);
    }
    test_mdvl_entry(0, 0, 3, 1);
    test_mdvl_entry(1, 1, 1, 2);
    test_mdvl_set(1);
    /* Without the switch: X4's +0xa8 as before (player 3's caller is not on the line). */
    mdv_line_on = 0;
    stats.slot = 3;
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[1] && test_mdvl_now() == test_mdv_scene[1] &&
           !mdv_line_swaps && !mdv_line_kept);
    mdv_line_on = 1;
    static const uint32_t clients[3] = {1, 3, 8};
    for (unsigned c = 0; c < 3; c++) {
        stats.slot = clients[c];
        memset(spl_speakers, 0, sizeof(spl_speakers));
        const LONG64 swaps = mdv_line_swaps, kept = mdv_line_kept;
        /* player 3's line (its scope): its own call is on the line; +0xa8 back after the request */
        assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[0] && test_mdvl_now() == test_mdv_scene[1]);
        /* player 1's (no scope, its speaker not noted): its own, the newest */
        assert(test_mdvl_ask(speaker1, 0) == test_mdv_scene[1] && test_mdvl_now() == test_mdv_scene[1]);
        /* player 8's: no picture of its own and none of everybody's: nobody on its line */
        assert(test_mdvl_ask(speaker8, 8) == NULL && test_mdvl_now() == test_mdv_scene[1]);
        /* player 3's speaker, noted in its scope and still speaking, asks again outside every scope:
         * still player 3's */
        speaker3[0x10] = 4;
        assert(test_mdvl_ask(speaker3, 0) == test_mdv_scene[0] && test_mdvl_now() == test_mdv_scene[1]);
        speaker3[0x10] = 0;
        assert(mdv_line_swaps == swaps + 3 && mdv_line_kept == kept + 1);
    }
}

static void test_mdvl_replaced(unsigned char *speaker1, unsigned char *speaker3, unsigned char *speaker8) {
    /* Everybody's picture (scene 2, newest): on every player's line, player 8's too. */
    test_mdvl_entry(2, 2, 0, 3);
    test_mdvl_set(2);
    stats.slot = 8;
    memset(spl_speakers, 0, sizeof(spl_speakers));
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[2] &&
           test_mdvl_ask(speaker8, 8) == test_mdv_scene[2] &&
           test_mdvl_ask(speaker1, 0) == test_mdv_scene[2]);
    /* Player 3's newer call (scene 3, seq 4) wins over everybody's for player 3 only. */
    test_mdvl_entry(3, 3, 3, 4);
    test_mdvl_set(3);
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[3] &&
           test_mdvl_ask(speaker1, 0) == test_mdv_scene[2] && test_mdvl_now() == test_mdv_scene[3]);
    /* A picture that ended (no longer in the manager's list) is nobody's line: player 3 falls
     * back to everybody's. */
    {
        unsigned char *next = NULL, *previous = NULL;
        memcpy(&next, test_mdv_node[3], 8);
        memcpy(&previous, test_mdv_node[3] + 8, 8);
        memcpy(previous, &next, 8);
        memcpy(next + 8, &previous, 8);
    }
    test_mdvl_set(2);
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[2]);
    /* Something inside the request starts another picture: that one stays (as mdv_begin left it). */
    test_mdvl_set(1);
    test_mdvl_inside = 4;
    assert(test_mdvl_ask(speaker8, 8) == test_mdv_scene[2] && test_mdvl_now() == test_mdv_scene[4]);
    test_mdvl_inside = -1;
    /* The UI's own notification cutscene (scene 4: listed, none of ours) stays X4's for every
     * player. */
    test_mdvl_set(4);
    {
        const LONG64 swaps = mdv_line_swaps;
        assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[4] &&
               test_mdvl_ask(speaker1, 0) == test_mdv_scene[4] && mdv_line_swaps == swaps);
    }
    /* Not on the game's thread, or md media not armed: X4's request with +0xa8 untouched. */
    test_mdvl_set(1);
    ui_thread = GetCurrentThreadId() + 1;
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[1]);
    ui_thread = GetCurrentThreadId();
    mdv_armed = 0;
    assert(test_mdvl_ask(speaker3, 3) == test_mdv_scene[1]);
    mdv_armed = 1;
    {
        char status[400];
        assert(mdv_status(status, sizeof(status)) > 0 && strstr(status, " line=1/"));
    }
    assert(mdv_line_set(0) == 0 && !mdv_line_on && mdv_line_set(1) == 1);
}

static void test_md_media_line(void) {
    const uint64_t issued_was = stats.issued;
    const DWORD ui_was = ui_thread;
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    const unsigned scope_was = pstk_scope_slot, depth_was = mpp_depth, depth1_was = mpp_depth1;
    const int spl_armed_was = spl_armed, armed_was = mdv_armed, on_was = mdv_line_on;
    unsigned char *const base_was = mdv_base;
    unsigned char manager_was[8];
    mdv_t table_was[MDV_MAX];
    memcpy(manager_was, X4P(MDV_MANAGER), 8);
    memcpy(table_was, mdv, sizeof(mdv));
    test_mdvl_setup();
    unsigned char speaker3[0x80], speaker1[0x80], speaker8[0x80];
    memset(speaker3, 0, sizeof(speaker3));
    memset(speaker1, 0, sizeof(speaker1));
    memset(speaker8, 0, sizeof(speaker8));
    {
        const uint64_t a = 0x30301, b = 0x10101, c = 0x80801;
        memcpy(speaker3 + 8, &a, 8);
        memcpy(speaker1 + 8, &b, 8);
        memcpy(speaker8 + 8, &c, 8);
    }
    test_mdvl_active(speaker1, speaker3, speaker8);
    test_mdvl_replaced(speaker1, speaker3, speaker8);
    spl_queue_original = NULL;
    memset(spl_speakers, 0, sizeof(spl_speakers));
    spl_speaker_next = 0;
    spl_request_data = NULL;
    spl_request_owner = 0;
    memcpy(mdv, table_was, sizeof(mdv));
    memcpy(X4P(MDV_MANAGER), manager_was, 8);
    spl_armed = spl_armed_was;
    mdv_armed = armed_was;
    mdv_line_on = on_was;
    mdv_base = base_was;
    pstk_scope_slot = scope_was;
    mpp_depth = depth_was;
    mpp_depth1 = depth1_was;
    stats.issued = issued_was;
    ui_thread = ui_was;
    stats.active = active_was;
    stats.slot = slot_was;
    puts("md media line: client-specific, shared, ended and nested pictures PASS");
}
