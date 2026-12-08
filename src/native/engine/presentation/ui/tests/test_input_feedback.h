/* presentation/ui/input_feedback.h: whose input a call of X4's feedback worker answers, the worker's arguments on the input's
 * own client and on the others, the voice line's speaker noted for the input's player during the call (and only then),
 * the thread's word watched, the rows and the status; the pins on a synthetic image; on the pinned image (below) the
 * worker's bytes, its tests and the three entries' calls. Synthetic: no X4 code runs. */
static unsigned test_ifb_slot;
static unsigned test_ifb_owner(void) {
    return test_ifb_slot;
}
static uint64_t test_ifb_word_value;
static uint64_t *test_ifb_word(void) {
    return &test_ifb_word_value;
}
static struct {
    void *manager, *data;
    int line, text, voice, calls;
    unsigned noted;
    float value;
} test_ifb_got;
static int test_ifb_draw;
static void test_ifb_original(void *manager, int line, int text, int voice, void *data, float value) {
    test_ifb_got.manager = manager;
    test_ifb_got.line = line;
    test_ifb_got.text = text;
    test_ifb_got.voice = voice;
    test_ifb_got.data = data;
    test_ifb_got.value = value;
    test_ifb_got.noted = spl_request_slot();
    ++test_ifb_got.calls;
    if (test_ifb_draw) {
        test_ifb_word_value = test_ifb_word_value * 6364136223846793005ull + 1442695040888963407ull;
    }
}
static void test_input_feedback(void) {
    const uint32_t saved_active = stats.active, saved_slot = stats.slot;
    const DWORD saved_ui = ui_thread;
    const uint64_t saved_issued = stats.issued;
    const unsigned saved_scope = pstk_scope_slot, depth = mpp_depth, depth1 = mpp_depth1;
    int (*const saved_catching)(void) = spl_catching_up;
    static unsigned char manager[0x200];
    memset(manager, 0, sizeof(manager));
    *(uint32_t *)(manager + IFB_STATE) = 4;
    stats.active = 1;
    ui_thread = GetCurrentThreadId();
    stats.issued = 77;
    mpp_depth = 0;
    mpp_depth1 = 0;
    spl_input_owner = 0;
    spl_catching_up = test_spl_catching_up;
    test_spl_catching = 0;
    /* the call's slot: slot k's scope; the replay outside every scope (the stock record's phase, the UI replay) slot 1's;
     * this client's presentation scope, its own UI and other threads nobody's */
    pstk_scope_slot = 0;
    InterlockedExchange(&pstk_replay_phase, 0);
    InterlockedExchange(&uirep_replaying, 0);
    InterlockedExchange(&pres_open, 0);
    assert(ifb_owner() == 0);
    InterlockedExchange(&pstk_replay_phase, 1);
    assert(ifb_owner() == 1);
    pstk_scope_slot = 3;
    assert(ifb_owner() == 3);
    pstk_scope_slot = 0;
    InterlockedExchange(&pres_open, 1);
    assert(ifb_owner() == 0);
    InterlockedExchange(&pres_open, 0);
    InterlockedExchange(&pstk_replay_phase, 0);
    InterlockedExchange(&uirep_replaying, 1);
    assert(ifb_owner() == 1);
    InterlockedExchange(&uirep_replaying, 0);
    InterlockedExchange(&pstk_replay_phase, 1);
    ui_thread = GetCurrentThreadId() + 1;
    assert(ifb_owner() == 0);
    ui_thread = GetCurrentThreadId();
    stats.active = 0;
    assert(ifb_owner() == 0);
    stats.active = 1;
    InterlockedExchange(&pstk_replay_phase, 0);
    /* the worker per case */
    ifb_original_test = test_ifb_original;
    ifb_owner_test = test_ifb_owner;
    ifb_word_test = test_ifb_word;
    ifb_own = ifb_held = ifb_passed = ifb_voiced = ifb_drew = 0;
    ifb_rows_written = ifb_rows_read = 0;
    memset(&test_ifb_got, 0, sizeof(test_ifb_got));
    void *const data = (void *)(uintptr_t)0x31c0f60;
    stats.slot = 2;
    test_ifb_slot =
            2; /* the input of client 2's own player: its text as it came, no voice (a session), noted for slot 2 */
    ifb_dispatch(0, 0, manager, 1234, 2, 2, data, 0.5f);
    assert(test_ifb_got.calls == 1 && test_ifb_got.manager == manager && test_ifb_got.line == 1234 &&
           test_ifb_got.text == 2 && test_ifb_got.voice == 0 && test_ifb_got.data == data &&
           test_ifb_got.value == 0.5f && test_ifb_got.noted == 2 && ifb_own == 1 && ifb_voiced == 1 &&
           !ifb_drew);
    assert(spl_input_owner == 0 && spl_request_slot() == 0); /* only during the call */
    test_ifb_slot = 1; /* slot 1's input on client 2: no text here, no voice, noted for slot 1 */
    ifb_dispatch(0, 0, manager, 1234, 3, 2, data, 0.0f);
    assert(test_ifb_got.calls == 2 && test_ifb_got.text == 0 && test_ifb_got.voice == 0 &&
           test_ifb_got.noted == 1 && ifb_held == 1 && ifb_voiced == 2);
    test_ifb_slot = 3;
    *(uint32_t *)(manager + IFB_STATE) = 2; /* slot 3's, a state without voice: held, not voiced */
    ifb_dispatch(0, 0, manager, 99, 2, 1, data, 0.0f);
    assert(test_ifb_got.text == 0 && test_ifb_got.voice == 0 && test_ifb_got.noted == 3 && ifb_held == 2 &&
           ifb_voiced == 2);
    test_ifb_slot = 2;
    test_spl_catching = 1; /* client 2's own input while it catches up after its join: held */
    ifb_dispatch(0, 0, manager, 5, 2, 2, data, 0.0f);
    assert(test_ifb_got.text == 0 && ifb_held == 3);
    test_spl_catching = 0;
    test_ifb_slot = 0; /* not a replayed input: as it came, nobody noted */
    ifb_dispatch(0, 0, manager, 7, 2, 2, data, 0.0f);
    assert(test_ifb_got.calls == 5 && test_ifb_got.text == 2 && test_ifb_got.voice == 0 &&
           test_ifb_got.noted == 0 && ifb_passed == 1);
    test_ifb_slot = 1;
    test_ifb_draw = 1; /* a call that moved the thread's word is counted */
    ifb_dispatch(0, 0, manager, 8, 2, 2, data, 0.0f);
    assert(ifb_drew == 1 && ifb_held == 4);
    test_ifb_draw = 0;
    {
        const unsigned noted = 5;
        spl_input_owner = noted;
        test_ifb_slot = 2; /* a call inside another's: the outer owner back after it */
        ifb_dispatch(0, 0, manager, 9, 2, 2, data, 0.0f);
        assert(test_ifb_got.noted == 2 && spl_input_owner == noted);
        spl_input_owner = 0;
    }
    stats.slot = 1;
    test_ifb_slot = 1; /* client 1, slot 1's own input */
    ifb_dispatch(0, 0, manager, 10, 2, 2, data, 0.0f);
    assert(test_ifb_got.text == 2 && ifb_own == 3);
    /* a cue's frame still names its own player first */
    test_ifb_slot = 2;
    pstk_scope_slot = 2;
    mpp_depth = 1;
    ifb_dispatch(0, 0, manager, 11, 2, 2, data, 0.0f);
    assert(test_ifb_got.noted == 2);
    pstk_scope_slot = 0;
    mpp_depth = 0;
    mpp_depth1 = 1;
    ifb_dispatch(0, 0, manager, 12, 2, 2, data, 0.0f);
    assert(test_ifb_got.noted == 1 && test_ifb_got.text == 0);
    mpp_depth1 = 0;
    stats.active = 0;
    test_ifb_slot = 0;
    *(uint32_t *)(manager + IFB_STATE) = 4; /* outside a session: as it came, voice too */
    ifb_dispatch(0, 0, manager, 13, 2, 2, data, 0.0f);
    assert(test_ifb_got.text == 2 && test_ifb_got.voice == 2 && ifb_passed == 2 && ifb_voiced == 2);
    stats.active = 1;
    *(uint32_t *)(manager + IFB_STATE) = 2;
    /* the rows, each once; the status */
    {
        static char rows[IFB_ROWS * 200 + 16];
        assert(ifb_rows_text(rows, sizeof(rows)) > 0 &&
               strstr(rows,
                      "INPUT_FEEDBACK tick=77 slot=2 kind=own site=0 caller=0 line=1234 text=2 voice=2 state=4 drew=0\n") &&
               strstr(rows, " slot=1 kind=held ") &&
               strstr(rows, " slot=3 kind=held site=0 caller=0 line=99 text=2 voice=1 state=2 drew=0") &&
               strstr(rows, " slot=0 kind=passed ") &&
               strstr(rows, " line=8 text=2 voice=2 state=2 drew=1") && !ifb_rows_text(rows, sizeof(rows)));
        char status[160];
        assert(ifb_status(status, sizeof(status)) > 0 &&
               strstr(status, " feedback=0/3/6/2/2/1 intact=1 why="));
    }
    /* the pins on a synthetic image: the worker's head, its tests and the three entries' calls; any byte off refuses
     * (laid out at the selected build's RVAs through X4B, where ifb_pins_at reads) */
    {
        const size_t size = x4_rva(IFB_WORKER) + 0x10000u;
        unsigned char *region = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        assert(region);
        assert(!ifb_pins_at(region));
        memcpy(X4B(region, IFB_WORKER), ifb_head, IFB_HEAD_SIZE);
        for (unsigned i = 0; i < sizeof(ifb_tests) / sizeof(ifb_tests[0]); i++) {
            memcpy(X4B(region, ifb_tests[i].rva), ifb_tests[i].bytes, ifb_tests[i].n);
        }
        assert(!ifb_pins_at(region));
        for (unsigned i = 0; i < 3; i++) {
            const int32_t rel = X4D(IFB_WORKER, ifb_entry_calls[i] + 5u);
            *X4B(region, ifb_entry_calls[i]) = 0xe8;
            memcpy(X4B(region, ifb_entry_calls[i]) + 1, &rel, 4);
        }
        assert(ifb_pins_at(region));
        X4B(region, ifb_tests[2].rva)[3] = 3;
        assert(!ifb_pins_at(region));
        X4B(region, ifb_tests[2].rva)[3] = 2;
        X4B(region, IFB_WORKER)[0x28] ^= 1;
        assert(!ifb_pins_at(region));
        X4B(region, IFB_WORKER)[0x28] ^= 1;
        {
            const int32_t rel = X4D(IFB_WORKER, ifb_entry_calls[1] + 5u) + 16;
            memcpy(X4B(region, ifb_entry_calls[1]) + 1, &rel, 4);
            assert(!ifb_pins_at(region));
        }
        VirtualFree(region, 0, MEM_RELEASE);
    }
    ifb_original_test = NULL;
    ifb_owner_test = NULL;
    ifb_word_test = NULL;
    ifb_rows_written = ifb_rows_read = 0;
    spl_input_owner = 0;
    stats.active = saved_active;
    stats.slot = saved_slot;
    ui_thread = saved_ui;
    stats.issued = saved_issued;
    pstk_scope_slot = saved_scope;
    mpp_depth = depth;
    mpp_depth1 = depth1;
    spl_catching_up = saved_catching;
    printf("input feedback per player: the call's slot (scope, replay phase, UI replay, own UI, presentation scope, other threads), the text "
           "option only for the input's own client, no voice in a session (as it came outside one), catch-up, the "
           "thread's word, rows, status, pins tests PASS\n");
}
/* The pinned image: the worker's first bytes and the tests its arguments meet, and the three entries' calls of it. */
static void test_input_feedback_image(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[32];
    assert(fread(&dos, 1, sizeof(dos), f) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           !fseek(f, dos.e_lfanew, SEEK_SET));
    assert(fread(&nt, 1, sizeof(nt), f) == sizeof(nt) && x4_select_timestamp(nt.FileHeader.TimeDateStamp) &&
           nt.FileHeader.NumberOfSections <= 32);
    const unsigned count = nt.FileHeader.NumberOfSections;
    assert(fread(sections, sizeof(*sections), count, f) == count);
    /* laid out as the image's build (X4B: the copy at the build's RVA, where ifb_pins_at reads it; the hotfix's are
     * 0x170 later), with room past the last read */
    const size_t size = x4_rva(IFB_WORKER) + 0x10000u;
    unsigned char *region = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(region);
    assert(test_pnat_file_bytes(f, sections, count, IFB_WORKER, 0x400,
                                X4B(region, IFB_WORKER))); /* the worker, its tests inside */
    assert(test_pnat_file_bytes(f, sections, count, 0x1257950u, 0x350,
                                X4B(region, 0x1257950u))); /* the three entries */
    assert(ifb_pins_at(region));
    /* the voice part: the universe's player (0x3d198f8 +0x230), its speaker 0x703ac0, Speak 0x55c750 with page 0x4f0a */
    {
        static const struct {
            unsigned site, target;
        } calls[] = {{0x1258016u, 0x703ac0u}, {0x1258055u, 0x55c750u}};
        for (unsigned i = 0; i < 2; i++) {
            int32_t rel;
            assert(*X4B(region, calls[i].site) == 0xe8);
            memcpy(&rel, X4B(region, calls[i].site) + 1, 4);
            assert(X4REL(calls[i].site + 5u, rel) == calls[i].target);
        }
        static const unsigned char page[5] = {0xba, 0x0a, 0x4f, 0x00, 0x00};
        assert(!memcmp(X4B(region, 0x1258050u), page, 5));
    }
    VirtualFree(region, 0, MEM_RELEASE);
    fclose(f);
    printf("pinned native image input feedback verified (the worker's head and tests, three entries, its speaker and Speak calls)\n");
}
