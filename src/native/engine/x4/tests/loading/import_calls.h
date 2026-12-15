/* determinism/random/load_keys.h: a load's import and activation scopes draw from a word keyed by
 * the object (the import's ordinal, the activated object's saved ID and level), whatever the
 * loading thread's word; the caller's word comes back, also for a scope inside a scope; observe
 * keeps X4's; outside the load and in a joiner's load X4's; unmapped by runtime ID or order and
 * rowed as such; draws between scopes counted; failures; rows and the order-free set; the pinned
 * build: both entries, the patch armed on the mapped image and run through, other pins reading X4's
 * bytes. */
static uint64_t test_lkey_word;
static uint64_t test_lkey_seen[4];
static unsigned test_lkey_n;
static unsigned char *test_lkey_child; /* an object the import "activates" from inside (NULL: none) */
static void *test_lkey_component; /* what the import puts into *b */
static void test_lkey_step(void) {
    uint64_t *w = lstr_word();
    *w = *w * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
}
/* What the NPC stamps do in an activation (0x6bd830): one draw. Level 3: no draw. */
static uint64_t test_lkey_attention(void *object, uint64_t level, void *r8, void *r9) {
    (void)object;
    (void)r8;
    (void)r9;
    if (test_lkey_n < 4) {
        test_lkey_seen[test_lkey_n++] = *lstr_word();
    }
    if (level != 3) {
        test_lkey_step();
    }
    return 0x77;
}
/* An import: a draw, an activation of a child inside it (its own scope), another draw; the
 * component into *b. */
static void *test_lkey_import(void *a, void *b, void *c, void *d, uint64_t e) {
    (void)a;
    (void)c;
    (void)d;
    if (test_lkey_n < 4) {
        test_lkey_seen[test_lkey_n++] = *lstr_word();
    }
    if (e != 0x55) {
        return NULL;
    }
    test_lkey_step();
    if (test_lkey_child) {
        lkey_attention_dispatch(test_lkey_child, 9, NULL, NULL, 0);
    }
    if (test_lkey_n < 4) {
        test_lkey_seen[test_lkey_n++] = *lstr_word();
    }
    test_lkey_step();
    memcpy(b, &test_lkey_component, 8);
    return b;
}
static void *test_lkey_throw(void *a, void *b, void *c, void *d, uint64_t e) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    *lstr_word() ^= 0x55;
    RaiseException(0xe04c4b59, 0, 0, NULL);
    return NULL;
}
static void test_lkey_reset(void) {
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        lkey_counts.calls[i] = lkey_counts.drew[i] = 0;
    }
    lkey_counts.imports = lkey_counts.unmapped = lkey_counts.outside = lkey_counts.passed =
            lkey_counts.joiner = lkey_counts.failures = lkey_counts.dropped = lkey_counts.other =
                    lkey_counts.byorder = lkey_counts.early = lkey_counts.early_drew = 0;
    lkey_counts.load_thread = (LONG)GetCurrentThreadId();
    lkey_counts.set = 0;
    lkey_counts.nrows = 0;
    lkey_why = "-"; /* the load under way (its first import seen) */
    lkey_thread.depth = 0;
    lkey_thread.have_exit = 0;
    lkey_thread.last_exit = 0;
    test_lkey_n = 0;
    memset(test_lkey_seen, 0, sizeof(test_lkey_seen));
}
static uint64_t test_lkey_pcg(uint64_t w) {
    return w * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
}
static void test_lkey_saved_and_unmapped(unsigned char *npc, unsigned char *stray) {
    const uint64_t akey = lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 11, 0);
    /* Two PCs whose loading words differ: the activation draws the same from the same key, each
     * PC's word back. */
    uint64_t sets[2] = {0, 0};
    for (unsigned pc = 0; pc < 2; pc++) {
        test_lkey_reset();
        test_lkey_word = pc ? 0x2222 : 0x1111;
        assert(lkey_attention_dispatch(npc, 11, NULL, NULL, 0) == 0x77);
        assert(test_lkey_seen[0] == akey && test_lkey_word == (pc ? 0x2222u : 0x1111u) &&
               lkey_counts.calls[1] == 1 && lkey_counts.drew[1] == 1 && lkey_counts.nrows == 1);
        assert(lkey_counts.rows[0].exit == test_lkey_pcg(akey) && lkey_counts.rows[0].word == akey &&
               lkey_counts.rows[0].depth == 1);
        sets[pc] = lkey_counts.set;
    }
    assert(sets[0] == sets[1] && sets[0]);
    {
        char text[256];
        assert(lkey_row_text(0, text, sizeof(text)) > 0 &&
               strstr(text, "kind=attention key=0000000000020001 level=11 ordinal=0 "));
        assert(!lkey_row_text(1, text, sizeof(text)));
    }
    /* Another level, another key; no draw: keyed, no row. */
    test_lkey_reset();
    lkey_attention_dispatch(npc, 9, NULL, NULL, 0);
    assert(test_lkey_seen[0] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 9, 0));
    lkey_attention_dispatch(npc, 3, NULL, NULL, 0);
    assert(lkey_counts.nrows == 1 && lkey_counts.drew[1] == 1 && lkey_counts.calls[1] == 2);
    /* An object without a saved ID (made by the load): keyed by its runtime ID (kob3: by order, one
     * PC's extra calls shift every later key); without either by the n-th such call, rowed as
     * unmapped. */
    test_lkey_reset();
    lkey_attention_dispatch(stray, 11, NULL, NULL, 0);
    lkey_attention_dispatch(NULL, 11, NULL, NULL, 0);
    assert(lkey_counts.unmapped == 2 && lkey_counts.byorder == 1 &&
           test_lkey_seen[0] ==
                   lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, LKEY_UNMAPPED, 11, 0x9999) &&
           test_lkey_seen[1] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, LKEY_UNMAPPED, 11, 1));
    {
        char text[256];
        assert(lkey_row_text(0, text, sizeof(text)) > 0 &&
               strstr(text, "kind=attention key=rid:9999 level=11 ordinal=0 "));
        assert(lkey_row_text(1, text, sizeof(text)) > 0 &&
               strstr(text, "kind=attention key=unmapped level=11 ordinal=1 ") && strstr(text, " caller=0"));
    }
}
static void test_lkey_nested(unsigned char *npc, unsigned char *station) {
    uint64_t sets[2] = {0, 0};
    /* Before the load's first import (the menu's objects, a count per PC): X4's word, counted; the
     * first import starts the keys. */
    test_lkey_reset();
    lkey_counts.load_thread = 0;
    test_lkey_word = 0x5555;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    lkey_attention_dispatch(npc, 3, NULL, NULL, 0);
    assert(test_lkey_seen[0] == 0x5555 && lkey_counts.early == 2 && lkey_counts.early_drew == 1 &&
           !lkey_counts.calls[1] && !lkey_counts.nrows && test_lkey_word == test_lkey_pcg(0x5555));
    {
        void *holder = NULL;
        test_lkey_component = station;
        test_lkey_n = 0;
        lkey_import_dispatch(NULL, &holder, NULL, NULL, 0x55, 0);
    }
    assert(lkey_counts.load_thread == (LONG)GetCurrentThreadId());
    test_lkey_n = 0;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(test_lkey_seen[0] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 11, 0) &&
           lkey_counts.calls[1] == 1);
    /* An import with an activation inside: the import keyed by its ordinal, the child by its own
     * key, the import's draws after the child go on from where the import's word stood; the saved
     * ID the import ended with in its row. */
    for (unsigned pc = 0; pc < 2; pc++) {
        test_lkey_reset();
        test_lkey_word = pc ? 0x2222 : 0x1111;
        test_lkey_child = npc;
        test_lkey_component = station;
        void *holder = NULL;
        assert(lkey_import_dispatch(NULL, &holder, NULL, NULL, 0x55, 0) == &holder && holder == station);
        const uint64_t ikey = lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_IMPORT, 0, 0, 1);
        assert(test_lkey_seen[0] == ikey &&
               test_lkey_seen[1] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 9, 0) &&
               test_lkey_seen[2] == test_lkey_pcg(ikey) && test_lkey_word == (pc ? 0x2222u : 0x1111u));
        assert(lkey_counts.nrows == 2 && lkey_counts.rows[0].kind == LKEY_KIND_ATTENTION &&
               lkey_counts.rows[0].depth == 2 && lkey_counts.rows[1].kind == LKEY_KIND_IMPORT &&
               lkey_counts.rows[1].key == 0x20002 && lkey_counts.rows[1].ordinal == 1 &&
               lkey_counts.rows[1].exit == test_lkey_pcg(test_lkey_pcg(ikey)) && !lkey_thread.depth);
        sets[pc] = lkey_counts.set;
        /* the second import of the load: ordinal 2 */
        test_lkey_n = 0;
        lkey_import_dispatch(NULL, &holder, NULL, NULL, 0x55, 0);
        assert(test_lkey_seen[0] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_IMPORT, 0, 0, 2));
    }
    assert(sets[0] == sets[1]);
    test_lkey_child = NULL;
}
static void test_lkey_threads_and_gaps(unsigned char *npc) {
    /* A scope on another thread than the load's first import: counted, rowed thread=other; the
     * load's own: thread=load. */
    assert(!lkey_counts.other && lkey_counts.load_thread == (LONG)GetCurrentThreadId());
    {
        char text[256];
        assert(lkey_row_text(1, text, sizeof(text)) > 0 && strstr(text, " thread=load"));
    }
    lkey_counts.load_thread = (LONG)GetCurrentThreadId() + 1;
    test_lkey_n = 0;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(lkey_counts.other == 1 && lkey_counts.rows[lkey_counts.nrows - 1].other == 1);
    {
        char text[256];
        assert(lkey_row_text(lkey_counts.nrows - 1, text, sizeof(text)) > 0 && strstr(text, " thread=other"));
    }
    lkey_counts.load_thread = (LONG)GetCurrentThreadId();
    /* The loading thread's word moved between two top-level scopes: counted outside. */
    test_lkey_reset();
    test_lkey_word = 0x1111;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(!lkey_counts.outside);
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(!lkey_counts.outside);
    test_lkey_word ^= 1;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(lkey_counts.outside == 1);
    assert(lkey_counts.nrows == 4 && lkey_counts.rows[2].kind == LKEY_KIND_GAP &&
           lkey_counts.rows[2].ordinal == 1 && lkey_counts.rows[2].word == 0x1111 &&
           lkey_counts.rows[2].exit == 0x1110 &&
           lkey_counts.rows[2].key == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 11, 0) &&
           lkey_counts.rows[3].kind == LKEY_KIND_ATTENTION);
    {
        char text[256];
        assert(lkey_row_text(2, text, sizeof(text)) > 0 && !strncmp(text, "kind=gap ", 9));
    }
    /* observe: X4's word and draws, rowed. */
    lkey_mode = LKEY_OBSERVE;
    test_lkey_reset();
    test_lkey_word = 0x1111;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(test_lkey_seen[0] == 0x1111 && test_lkey_word == test_lkey_pcg(0x1111) &&
           lkey_counts.drew[1] == 1 && lkey_counts.nrows == 1 && lkey_counts.rows[0].word == 0x1111);
}
static void test_lkey_exits(unsigned char *npc) {
    /* Outside the load (tick 1 admitted: boot phase 3), no session, off, or a joiner's load: X4's
     * word, untouched. */
    lkey_mode = LKEY_ON;
    test_lkey_reset();
    boot_phase = 3;
    test_lkey_word = 0x4444;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(test_lkey_seen[0] == 0x4444 && !lkey_counts.calls[1] && lkey_counts.passed == 1);
    boot_phase = 2;
    stats.active = 0;
    test_lkey_n = 0;
    test_lkey_word = 0x4444;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(test_lkey_seen[0] == 0x4444 && !lkey_counts.calls[1]);
    stats.active = 1;
    lkey_joiner_test = 1;
    test_lkey_n = 0;
    test_lkey_word = 0x4444;
    lkey_import_dispatch(NULL, NULL, NULL, NULL, 0, 0);
    assert(test_lkey_seen[0] == 0x4444 && !lkey_counts.calls[0] && lkey_counts.joiner == 1);
    lkey_joiner_test = 0;
    lkey_mode = LKEY_OFF;
    test_lkey_n = 0;
    test_lkey_word = 0x4444;
    lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    assert(test_lkey_seen[0] == 0x4444 && !lkey_counts.calls[1]);
    /* Fail closed: an exception through the scope (the word comes back, the gate stops). */
    lkey_mode = LKEY_ON;
    test_lkey_reset();
    lkey_import_test = test_lkey_throw;
    test_lkey_word = 0x3333;
    int caught = 0;
    __try {
        lkey_import_dispatch(NULL, NULL, NULL, NULL, 0, 0);
    } __except (GetExceptionCode() == 0xe04c4b59 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        caught = 1;
    }
    assert(caught && test_lkey_word == 0x3333 && lkey_counts.failures == 1 && !strcmp(lkey_why, "unwound") &&
           !lkey_check() && !lkey_thread.depth);
    lkey_import_test = test_lkey_import;
    test_lkey_reset();
    /* Rows past LKEY_ROWS are counted, the set keeps every one. */
    for (unsigned i = 0; i < LKEY_ROWS + 3; i++) {
        lkey_attention_dispatch(npc, 11, NULL, NULL, 0);
    }
    assert(lkey_counts.nrows == LKEY_ROWS && lkey_counts.dropped == 3 &&
           lkey_counts.drew[1] == (LONG64)(LKEY_ROWS + 3));
    {
        char out[640];
        assert(lkey_status(out, sizeof(out)) > 0 && strstr(out, "mode=on installed=0 intact=1 ") &&
               strstr(out, " dropped=3 ") && strstr(out, " failures=0 other=0"));
    }
}
static void test_load_keys(void) {
    const uint64_t saved_issued = stats.issued;
    const uint32_t saved_active = stats.active;
    const int saved_boot = boot_mode, saved_phase = boot_phase;
    world_identity_entry *prior = world_identities;
    const LONG64 prior_count = world_identity_count;
    const LONG prior_sealed = world_identity_sealed;
    world_identities = VirtualAlloc(NULL, sizeof(world_identity_entry) * WORLD_IDENTITY_CAPACITY,
                                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(world_identities);
    world_identity_count = 0;
    world_identity_sealed = 0;
    stats.active = 1;
    stats.issued = 0;
    boot_mode = 1;
    boot_phase = 2;
    lkey_import_test = test_lkey_import;
    lkey_attention_test = test_lkey_attention;
    lstr_word_test = &test_lkey_word;
    lkey_joiner_test = 0;
    lkey_mode = LKEY_ON;
    test_lkey_reset();
    test_lkey_child = NULL;
    /* Synthetic actors use distinct runtime and saved identities. */
    static unsigned char npc[0x20], station[0x20], stray[0x20];
    *(uint64_t *)(npc + 8) = 0x10001;
    *(uint64_t *)(station + 8) = 0x9002;
    *(uint64_t *)(stray + 8) = 0x9999;
    assert(world_identity_record(0x10001, 0x20001) && world_identity_record(0x9002, 0x20002));
    test_lkey_saved_and_unmapped(npc, stray);
    test_lkey_nested(npc, station);
    test_lkey_threads_and_gaps(npc);
    test_lkey_exits(npc);
    /* Arming refusals on the zero image. */
    lkey_installed = 0;
    assert(!lkey_arm(LKEY_ON) && !strncmp(lkey_why, "pins:", 5) && !lkey_installed && lkey_mode == LKEY_OFF);
    assert(lkey_arm(LKEY_OFF) && lkey_mode == LKEY_OFF);
    lkey_import_test = NULL;
    lkey_attention_test = NULL;
    lstr_word_test = NULL;
    lkey_joiner_test = -1;
    test_lkey_reset();
    lkey_why = "off";
    VirtualFree(world_identities, 0, MEM_RELEASE);
    world_identities = prior;
    world_identity_count = prior_count;
    world_identity_sealed = prior_sealed;
    stats.issued = saved_issued;
    stats.active = saved_active;
    boot_mode = saved_boot;
    boot_phase = saved_phase;
    printf("load keys: an activation keyed by the saved ID and level on two PCs' words, an import "
           "by its ordinal with a child "
           "scope inside, the word back, unmapped by runtime ID or order, early calls X4's, draws "
           "between scopes counted, observe, outside the load and a "
           "joiner's load X4's, unwound, rows and set PASS\n");
}
