/* determinism/scripts/npc/speech_language.h: a line's length comes from the launcher's table
 * (the game's English counts), the same on every client whatever its own slot (1, 2, 3, 8)
 * and whatever X4's count in this PC's language says; a line the table lacks gets SLANG_MISS;
 * no session: X4's own count; a bad table file is refused (old table kept); the pins on the
 * real image and the speak timer's block check with the site re-pointed. */
static unsigned test_slang_calls;
static double test_slang_count(void *database, void *text, size_t start,
                               double factor) {   /* X4's count in "this PC's language" */
    (void)database;
    (void)text;
    (void)start;
    ++test_slang_calls;
    return 57.0 * factor * 1.3;
}
static size_t test_slang_file(unsigned char *out, const uint32_t *rows, uint32_t count) {
    static const unsigned char magic[8] = {'X', '4', 'L', 'S', 'P', 'L', '1', 0};
    const uint32_t zero = 0;
    memcpy(out, magic, 8);
    memcpy(out + 8, &count, 4);
    memcpy(out + 12, &zero, 4);
    memcpy(out + 16, rows, (size_t)count * 12u);
    return 16u + (size_t)count * 12u;
}
static void test_slang_tables(unsigned char *file, const uint32_t *rows) {
    /* bad files are refused and the table stays: magic, size, order (a repeat or a step back),
     * the reserved word */
    {
        size_t n = test_slang_file(file, rows, 4);
        file[0] = 'Y';
        assert(!slang_take(file, n));
        file[0] = 'X';
        assert(!slang_take(file, n - 1) && !slang_take(file, 15) && !slang_take(NULL, 0));
        uint32_t bad[] = {10002, 555, 31, 10002, 555, 12};
        assert(!slang_take(file, test_slang_file(file, bad, 2)));
        uint32_t back[] = {20102, 1, 7, 10002, 1, 7};
        assert(!slang_take(file, test_slang_file(file, back, 2)));
        n = test_slang_file(file, rows, 4);
        file[12] = 1;
        assert(!slang_take(file, n));
        assert(slang.entries == 4);
        assert(slang_take(file, test_slang_file(file, rows, 0)) && slang.entries == 0 &&
               !slang.table);   /* an empty table is a table */
        uint32_t p = 0;
        assert(!slang_find(20201, 504, &p));
    }
    assert(!slang_load(NULL) && !strcmp(slang.why, "path") && !slang_load("") &&
           !slang_load("Z:/no/such/x4ls-speech-lengths.bin") && !strcmp(slang.why, "no_file"));
    {
        char out[200];
        assert(slang_status(out, sizeof(out)) && strstr(out, "entries=0 hits=4 misses=4 x4=3"));
    }
}

static void test_speech_language(void) {
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    static unsigned char file[16 + 12 * 8], speak[0x100];
    static const uint32_t rows[] = {10002, 555, 31, 10002, 1131, 12, 20102, 1131, 7, 20201, 504, 64};
    slang.count_test = test_slang_count;
    test_slang_calls = 0;
    slang.hits = slang.misses = slang.x4 = 0;
    assert(slang_take(file, test_slang_file(file, rows, 4)) && slang.entries == 4);
    {
        uint32_t p = 0;
        assert(slang_find(20102, 1131, &p) && p == 7 && slang_find(10002, 555, &p) && p == 31 &&
               !slang_find(10002, 556, &p) && !slang_find(1, 1, &p) && !slang_find(30000, 1, &p));
    }
    /* a session: the table's count x 0.08 on every client, X4's count never asked */
    slang.on = 1;
    stats.active = 1;
    static const unsigned slots[] = {1, 2, 3, PILOT_SLOTS};
    for (unsigned i = 0; i < sizeof(slots) / sizeof(*slots); i++) {
        stats.slot = slots[i];
        uint32_t page = 20201, line = 504;
        memcpy(speak + SLANG_SPEAK_PAGE, &page, 4);
        memcpy(speak + SLANG_SPEAK_LINE, &line, 4);
        assert(slang_duration(NULL, NULL, 0, speak) == 64 * SLANG_FACTOR);
        page = 99999;
        memcpy(speak + SLANG_SPEAK_PAGE, &page,
               4);   /* a mod's line: the fixed miss, also the same everywhere */
        assert(slang_duration(NULL, NULL, 0, speak) == SLANG_MISS * SLANG_FACTOR);
    }
    assert(slang.hits == 4 && slang.misses == 4 && slang.x4 == 0 && test_slang_calls == 0);
    /* no session (single player, the start menu) or off: X4's own count in its language */
    stats.active = 0;
    assert(slang_duration(NULL, NULL, 0, speak) == 57.0 * SLANG_FACTOR * 1.3 && slang.x4 == 1 &&
           test_slang_calls == 1);
    stats.active = 1;
    slang.on = 0;
    assert(slang_duration(NULL, NULL, 0, speak) == 57.0 * SLANG_FACTOR * 1.3 && slang.x4 == 2);
    slang.on = 1;
    assert(slang_duration(NULL, NULL, 0, NULL) == 57.0 * SLANG_FACTOR * 1.3 &&
           slang.x4 == 3);   /* no speak data: X4's */
    test_slang_tables(file, rows);
    slang.count_test = NULL;
    slang.on = 0;
    slang.hits = slang.misses = slang.x4 = 0;
    slang.why = "off";
    stats.active = active_was;
    stats.slot = slot_was;
}
static void test_slang_site(void) {
    assert(slang_pins());
    {
        const unsigned at[] = {
                SLANG_SITE,       SLANG_SITE + 1u, 0x56179eu, SLANG_FACTOR_LOAD + 8u, SLANG_FACTOR_LOAD + 17u,
                SLANG_FACTOR_LOAD};
        for (unsigned i = 0; i < sizeof(at) / sizeof(*at); i++) {
            X4P(at[i])[0] ^= 1;
            assert(!slang_pins());
            X4P(at[i])[0] ^= 1;
        }
    }
    assert(slang_pins() && speak_timer_block_ok());
    /* the block check with the site re-pointed: X4's call stands in for ours; any other value
     * fails it */
    {
        unsigned char original[5];
        memcpy(original, X4P(SLANG_SITE), 5);
        speak_duration_site.on = 1;
        memcpy(speak_duration_site.original, original, 5);
        memcpy(speak_duration_site.patched, "\xe8\x11\x22\x33\x44", 5);
        memcpy(X4P(SLANG_SITE), speak_duration_site.patched, 5);
        assert(speak_timer_block_ok());
        X4P(SLANG_SITE + 2)[0] ^= 1;
        assert(!speak_timer_block_ok());
        X4P(SLANG_SITE + 2)[0] ^= 1;
        memcpy(X4P(SLANG_SITE), original, 5);
        assert(!speak_timer_block_ok());   /* our call lost: fails too */
        speak_duration_site.on = 0;
        assert(speak_timer_block_ok());
    }
}

static void test_speech_language_native_image(const char *path) {
    unsigned char *const prior = image;
    const uint32_t active_was = stats.active;
    image = test_pmath_map(path);
    test_slang_site();
    /* armed only after the speak timer, before the first tick */
    {
        const int installed_was = speak_timer_installed;
        const uint64_t issued_was = stats.issued;
        speak_timer_installed = 0;
        stats.issued = 0;
        assert(!slang_arm(NULL) && !strcmp(slang.why, "speak_timer") && !slang.installed);
        speak_timer_installed = 1;
        assert(slang_arm(NULL) && slang.installed && slang.on && X4P(SLANG_SITE)[0] == 0xe8 &&
               speak_duration_site.on && speak_timer_block_ok() && slang.entries == 0 &&
               !strcmp(slang.why, "path"));
        slang_restore();
        assert(!slang.installed && !slang.on && !speak_duration_site.on && slang_pins() &&
               speak_timer_block_ok());
        speak_timer_installed = installed_was;
        stats.issued = issued_was;
    }
    VirtualFree(slang.page, 0, MEM_RELEASE);
    slang.page = NULL;
    slang.why = "off";
    slang.hits = slang.misses = slang.x4 = 0;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    stats.active = active_was;
    puts("Speech language duration call, factor, arm, block pin and restore PASS");
}
