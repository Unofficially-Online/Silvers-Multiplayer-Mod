/* Exercise the emitted instructions against synthetic Move callers, without a running game.
 * Count resets and returns independently. Returning into a reset call would miss the landing. */
static const unsigned test_hown_clients[] = {1, 2, 3, 8};
#define TEST_HOWN_CLIENTS (sizeof(test_hown_clients) / sizeof(*test_hown_clients))

typedef void (*test_hown_site_fn)(void *player, void *unused, void *unused2, volatile LONG *counts);
static test_hown_site_fn test_hown_judge_program(unsigned char *page) {
    DWORD old;
    assert(page);
    const unsigned n = hown_judge_write(page, &hown_judge);
    assert(n == HOWN_JUDGE_STUB_SIZE && !memcmp(page, hown_judge_head, HOWN_JUDGE_SITE_SIZE));
    assert(n <= 0x40u);
    /* the reset's stand-in at page+0x40: lock inc dword [r9] (counts[0]); ret */
    {
        static const unsigned char reset[] = {0xf0, 0x41, 0xff, 0x01, 0xc3};
        memcpy(page + 0x40, reset, sizeof(reset));
    }
    /* Build the caller with the player in r15 and a counter on each return path. */
    unsigned char *f = page + 0x80;
    unsigned k = 0;
    f[k++] = 0x41;
    f[k++] = 0x57;
    f[k++] = 0x49;
    f[k++] = 0x89;
    f[k++] = 0xcf;
    {
        const int32_t rel = (int32_t)(page - (f + k + 5));
        hown_judge_site(f + k, rel);
        k += HOWN_JUDGE_SITE_SIZE;
    }
    {
        const int32_t rel = (int32_t)((page + 0x40) - (f + k + 5));
        f[k++] = 0xe8;
        memcpy(f + k, &rel, 4);
        k += 4;
    }
    /* Match the distance from the site's return address to the no-reset target. */
    assert(k == 5u + (HOWN_JUDGE_CALL - HOWN_JUDGE_SITE) + 5u && k - (5u + 5u) == HOWN_JUDGE_RESUME_SKIP);
    f[k++] = 0xf0;
    f[k++] = 0x41;
    f[k++] = 0xff;
    f[k++] = 0x41;
    f[k++] = 0x04;
    f[k++] = 0x41;
    f[k++] = 0x5f;
    f[k++] = 0xc3;
    assert(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old));
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    return (test_hown_site_fn)(void *)f;
}

static void test_hown_judge_moves(unsigned char p[][16]) {
    unsigned char *page = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const test_hown_site_fn site = test_hown_judge_program(page);
    static volatile LONG counts[2]; /* resets, landings at X4's no-reset target */
    for (unsigned c = 0; c < TEST_HOWN_CLIENTS; c++) {
        const unsigned own = test_hown_clients[c];
        if (own > PILOT_SLOTS) {
            continue;
        }
        hown_judge.own = p[own];
        hown_judge.skipped = hown_judge.kept = 0;
        counts[0] = counts[1] = 0;
        /* One reset, one landing per Move. */
        for (unsigned s = 1; s <= PILOT_SLOTS; s++) {
            site(p[s], NULL, NULL, counts);
        }
        assert(counts[0] == 1 && counts[1] == (LONG)PILOT_SLOTS && hown_judge.kept == 1 &&
               hown_judge.skipped == (LONG64)(PILOT_SLOTS - 1));
        /* An empty cell keeps every Move. */
        hown_judge.own = NULL;
        counts[0] = counts[1] = 0;
        hown_judge.kept = 0;
        for (unsigned s = 1; s <= PILOT_SLOTS; s++) {
            site(p[s], NULL, NULL, counts);
        }
        assert(counts[0] == (LONG)PILOT_SLOTS && counts[1] == (LONG)PILOT_SLOTS &&
               hown_judge.kept == (LONG64)PILOT_SLOTS && hown_judge.skipped == (LONG64)(PILOT_SLOTS - 1));
    }
    VirtualFree(page, 0, MEM_RELEASE);
}

static void test_hown_judge_cells(unsigned char p[][16]) {
    for (unsigned c = 0; c < TEST_HOWN_CLIENTS; c++) {
        if (test_hown_clients[c] > PILOT_SLOTS) {
            continue;
        }
        hown_own_test = test_hown_clients[c];
        hown_judge.own = NULL;
        hown_judge_refresh();
        assert(hown_judge.own == (void *)p[test_hown_clients[c]]);
    }
    hown_own_test = 2;
    hown_judge.own = NULL;
    pstk_scope_slot = 2;
    hown_judge_refresh();
    assert(!hown_judge.own);
    pstk_scope_slot = 0;
    ui_thread = GetCurrentThreadId() + 1;
    hown_judge_refresh();
    assert(!hown_judge.own);
    ui_thread = GetCurrentThreadId();
    hown_mode = HOWN_OBSERVE;
    hown_judge.own = p[2];
    hown_judge_refresh();
    assert(!hown_judge.own);
    hown_mode = HOWN_ON;
    hown_judge_installed = 0;
    hown_judge_refresh();
    assert(!hown_judge.own);
    hown_judge_installed = 1;
    pslots[2].player = NULL;
    hown_judge_refresh();
    assert(!hown_judge.own); /* no player for its slot yet: X4's check */
    {
        char row[384];
        hown_judge.skipped = 3;
        hown_judge.kept = 1;
        assert(hown_status(row, sizeof(row)) && strstr(row, " judge=1/3/1 judge_why=-"));
    }
}

static void test_head_own_judge(void) {
    static unsigned char p[PILOT_SLOTS + 1][16];
    test_hown_judge_moves(p);
    static unsigned char universe[0x400];
    unsigned char *at = universe;
    unsigned char *const volatile *const was_universe = hown_universe;
    const DWORD thread = ui_thread;
    const unsigned scope = pstk_scope_slot;
    const int mode = hown_mode, installed = hown_judge_installed;
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(pslots));
    {
        unsigned char *const one = p[1];
        memcpy(universe + HOWN_UNIVERSE_PLAYER, &one, 8);
    }
    for (unsigned s = 2; s <= PILOT_SLOTS; s++) {
        pslots[s].player = p[s];
    }
    hown_universe = (unsigned char *const volatile *)&at;
    ui_thread = GetCurrentThreadId();
    pstk_scope_slot = 0;
    hown_mode = HOWN_ON;
    hown_judge_installed = 1;
    test_hown_judge_cells(p);
    memcpy(pslots, saved, sizeof(pslots));
    hown_universe = was_universe;
    ui_thread = thread;
    pstk_scope_slot = scope;
    hown_mode = mode;
    hown_judge_installed = installed;
    hown_own_test = 0;
    hown_judge.own = NULL;
    hown_judge.skipped = hown_judge.kept = 0;
    puts("head own judge: local and unowned Moves reset, all Moves reach the next instruction PASS");
}

typedef void (*test_hown_blur_fn)(void *player, void *unused, volatile LONG *zero, volatile LONG *ran);
static test_hown_blur_fn test_hown_blur_program(unsigned char *page) {
    DWORD old;
    assert(page);
    unsigned char *f = page + 0x80;
    const unsigned n = hown_blur_write(page, &hown_blur, f + 23);
    assert(n == HOWN_BLUR_STUB_SIZE && HOWN_BLUR_STUB + HOWN_BLUR_STUB_SIZE <= PVIEW_PAGE &&
           HOWN_BLUR_STUB >= HOWN_JUDGE_STUB + HOWN_JUDGE_STUB_SIZE);
    assert(!memcmp(page, hown_blur_head, 4));
    /* Build the caller with the player in r15 and a counter on each return path. */
    unsigned k = 0;
    f[k++] = 0x41;
    f[k++] = 0x57;
    f[k++] = 0x53;
    f[k++] = 0x49;
    f[k++] = 0x89;
    f[k++] = 0xcf;
    {
        const int32_t rel = (int32_t)(page - (f + k + 5));
        f[k++] = 0xe8;
        memcpy(f + k, &rel, 4);
        k += 4;
    }
    f[k++] = 0x0f;
    f[k++] = 0x0b; /* ud2: never run (the test's rest) */
    f[k++] = 0x74;
    f[k++] = 0x05;
    f[k++] = 0x41;
    f[k++] = 0xff;
    f[k++] = 0x01;
    f[k++] = 0xeb;
    f[k++] = 0x03;
    f[k++] = 0x41;
    f[k++] = 0xff;
    f[k++] = 0x00;
    assert(k == 23);
    f[k++] = 0x5b;
    f[k++] = 0x41;
    f[k++] = 0x5f;
    f[k++] = 0xc3;
    assert(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old));
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    return (test_hown_blur_fn)(void *)f;
}

static void test_hown_blur_moves(unsigned char p[][0x80]) {
    unsigned char *page = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const test_hown_blur_fn site = test_hown_blur_program(page);
    /* odd slots' players have a parent (+0x70), even ones none: the je's flags are X4's test of rbx */
    for (unsigned s = 1; s <= PILOT_SLOTS; s++) {
        void *const parent = (s & 1) ? (void *)p[0] : NULL;
        memcpy(p[s] + 0x70, &parent, 8);
    }
    volatile LONG zero = 0, ran = 0;
    for (unsigned c = 0; c < TEST_HOWN_CLIENTS; c++) {
        const unsigned own = test_hown_clients[c];
        if (own > PILOT_SLOTS) {
            continue;
        }
        hown_blur.own = p[own];
        hown_blur.skipped = hown_blur.kept = 0;
        zero = ran = 0;
        /* every slot's Move: only this client's own player's runs the blur's block */
        for (unsigned s = 1; s <= PILOT_SLOTS; s++) {
            site(p[s], NULL, &zero, &ran);
        }
        assert(hown_blur.kept == 1 && hown_blur.skipped == (LONG64)(PILOT_SLOTS - 1));
        assert((own & 1) ? (ran == 1 && zero == 0) : (ran == 0 && zero == 1));
        /* An empty cell keeps every Move. */
        hown_blur.own = NULL;
        zero = ran = 0;
        hown_blur.kept = hown_blur.skipped = 0;
        for (unsigned s = 1; s <= PILOT_SLOTS; s++) {
            site(p[s], NULL, &zero, &ran);
        }
        assert(ran == (LONG)((PILOT_SLOTS + 1) / 2) && zero == (LONG)(PILOT_SLOTS / 2) &&
               hown_blur.kept == (LONG64)PILOT_SLOTS && !hown_blur.skipped);
    }
    VirtualFree(page, 0, MEM_RELEASE);
}

static void test_hown_blur_cells(unsigned char p[][0x80]) {
    for (unsigned c = 0; c < TEST_HOWN_CLIENTS; c++) {
        if (test_hown_clients[c] > PILOT_SLOTS) {
            continue;
        }
        hown_own_test = test_hown_clients[c];
        hown_blur.own = NULL;
        hown_judge_refresh();
        assert(hown_blur.own == (void *)p[test_hown_clients[c]] && !hown_judge.own);
    }
    hown_own_test = 2;
    pstk_scope_slot = 2;
    hown_blur.own = NULL;
    hown_judge_refresh();
    assert(!hown_blur.own);
    pstk_scope_slot = 0;
    hown_mode = HOWN_OBSERVE;
    hown_blur.own = p[2];
    hown_judge_refresh();
    assert(!hown_blur.own);
    hown_mode = HOWN_ON;
    hown_judge_installed = 1;
    hown_blur_installed = 0;
    hown_blur.own = p[2];
    hown_judge_refresh();
    assert(!hown_blur.own && hown_judge.own == (void *)p[2]);
    {
        char row[512];
        hown_blur_installed = 1;
        hown_blur.skipped = 4;
        hown_blur.kept = 2;
        hown_blur_why = "-";
        assert(hown_status(row, sizeof(row)) && strstr(row, " blur=1/4/2 blur_why=-"));
    }
}

static void test_head_own_blur(void) {
    static unsigned char p[PILOT_SLOTS + 1][0x80];
    test_hown_blur_moves(p);
    static unsigned char universe[0x400];
    unsigned char *at = universe;
    unsigned char *const volatile *const was_universe = hown_universe;
    const DWORD thread = ui_thread;
    const unsigned scope = pstk_scope_slot;
    const int mode = hown_mode, judge = hown_judge_installed, blur = hown_blur_installed;
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(pslots));
    {
        unsigned char *const one = p[1];
        memcpy(universe + HOWN_UNIVERSE_PLAYER, &one, 8);
    }
    for (unsigned s = 2; s <= PILOT_SLOTS; s++) {
        pslots[s].player = p[s];
    }
    hown_universe = (unsigned char *const volatile *)&at;
    ui_thread = GetCurrentThreadId();
    pstk_scope_slot = 0;
    hown_mode = HOWN_ON;
    hown_judge_installed = 0;
    hown_blur_installed = 1;
    test_hown_blur_cells(p);
    memcpy(pslots, saved, sizeof(pslots));
    hown_universe = was_universe;
    ui_thread = thread;
    pstk_scope_slot = scope;
    hown_mode = mode;
    hown_judge_installed = judge;
    hown_blur_installed = blur;
    hown_own_test = 0;
    hown_judge.own = hown_blur.own = NULL;
    hown_blur.skipped = hown_blur.kept = 0;
    hown_judge.skipped = hown_judge.kept = 0;
    puts("head own blur: local Move and empty cell keep the parent test, foreign Moves skip blur PASS");
}
#undef TEST_HOWN_CLIENTS
