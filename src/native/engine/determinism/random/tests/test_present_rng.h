/* native_gate_present_rng (determinism/random/present_rng.h): a wrapped call runs with the thread's word set to a private word and puts
 * the caller's back, also through an exception; nested calls; other threads, boot frames and not installed pass through on
 * the caller's word; status. Native image: both entries' first instructions, the hull hit's and the attacked event's calls. */
static uint64_t test_prng_word, test_prng_seen;
static unsigned test_prng_calls, test_prng_nest, test_prng_throw, test_prng_depth_seen;
static uint64_t *test_prng_word_fn(void) {
    return &test_prng_word;
}
static unsigned test_prng_scope_value;
static unsigned test_prng_scope(void) {
    return test_prng_scope_value;
}
static uint64_t test_prng_effect_original(void *a1, void *a2, void *a3, void *a4, uint64_t a5, uint64_t a6,
                                          uint64_t a7, uint64_t a8, uint64_t a9, uint64_t a10) {
    (void)a2;
    (void)a3;
    (void)a4;
    (void)a6;
    (void)a7;
    (void)a8;
    (void)a9;
    (void)a10;
    ++test_prng_calls;
    test_prng_seen = test_prng_word;
    test_prng_depth_seen = rid_load_effect_depth;
    test_prng_word =
            render_rng_step(render_rng_step(test_prng_word)); /* two draws on whatever word is the thread's */
    if (test_prng_nest) {
        test_prng_nest = 0;
        prng_effect(a1, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0);
    }
    if (test_prng_throw) {
        RaiseException(0xe0505247, 0, 0, NULL);
    }
    return (uint64_t)(uintptr_t)a1 + a5;
}
static void test_prng_combat_original(void *player) {
    (void)player;
    ++test_prng_calls;
    test_prng_word = render_rng_step(test_prng_word);
}
static int test_prng_throwing(void) {
    int caught = 0;
    __try {
        prng_effect((void *)(uintptr_t)1, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        caught = 1;
    }
    return caught;
}
/* Every test call of the effect from one site (one return address), as X4's calls from one place. */
static __attribute__((noinline)) uint64_t test_prng_effect_at_site(void *a1, uint64_t a5) {
    volatile uint64_t r = prng_effect(a1, NULL, NULL, NULL, a5, 0, 0, 0, 0, 0);
    return r;
}
static int test_prng_unpicked_yes(void *player) {
    return player != NULL;
}
static DWORD WINAPI test_prng_foreign(LPVOID unused) {
    (void)unused;
    prng_combat(NULL);
    return 0;
}
static void test_present_rng(void) {
    const uint64_t saved_issued = stats.issued;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    const int saved_phase = boot_phase;
    const int saved_installed = prng_installed;
    prng_word_test = test_prng_word_fn;
    prng_effect_original_test = test_prng_effect_original;
    prng_combat_original_test = test_prng_combat_original;
    prng_scope_test = test_prng_scope;
    test_prng_scope_value = VIEW_UI_NONE;
    prng_effect_tick = UINT64_MAX;
    stats.active = 1;
    boot_phase = 3;
    stats.issued = 2321;
    ui_thread = GetCurrentThreadId();
    prng_installed = 1;
    memset(prng_calls, 0, sizeof(prng_calls));
    memset(prng_drew, 0, sizeof(prng_drew));
    memset(prng_draws, 0, sizeof(prng_draws));
    prng_failures = prng_foreign = 0;
    /* A keyed scope's word: the effect draws twice, but from a private word; the caller's word is untouched. */
    test_prng_word = 0x1234;
    assert(test_prng_effect_at_site((void *)(uintptr_t)0x100, 5) == 0x105 && test_prng_word == 0x1234 &&
           test_prng_seen != 0x1234);
    assert(prng_calls[0] == 1 && prng_drew[0] == 1 && prng_draws[0] == 2);
    /* Two calls: two other words (the call's ordinal), never the caller's; and the same calls on another client (the tick's
     * ordinals afresh) take the same words: an effect's word is its call's (tick, site, owner, ordinal). */
    {
        const uint64_t first = test_prng_seen;
        test_prng_effect_at_site(NULL, 0);
        const uint64_t second = test_prng_seen;
        assert(second != first && test_prng_word == 0x1234);
        prng_effect_tick = UINT64_MAX;
        test_prng_effect_at_site((void *)(uintptr_t)0x100, 5);
        assert(test_prng_seen == first);
        test_prng_effect_at_site(NULL, 0);
        assert(test_prng_seen == second);
        stats.issued = 2322;
        test_prng_effect_at_site(NULL, 0);
        assert(test_prng_seen != first && test_prng_seen != second);
        stats.issued = 2321;
    }
    /* Traced ticks: every call a row (kind 1), swapped or not, with the word it found and its draws. */
    {
        const LONG64 rows = prng_rows;
        prng_trace_first = prng_trace_last = stats.issued;
        test_prng_effect_at_site(NULL, 0);
        assert(prng_rows == rows + 1 && prng_rows_ring[rows % PRNG_ROWS].kind == 1 &&
               prng_rows_ring[rows % PRNG_ROWS].swapped == 1 &&
               prng_rows_ring[rows % PRNG_ROWS].found == (uint32_t)0x1234 &&
               prng_rows_ring[rows % PRNG_ROWS].draws == 2);
        char text[256];
        assert(prng_row_text((uint64_t)rows, text, sizeof(text)) > 0 &&
               strstr(text, "kind=1 scope=0 swapped=1 found=00001234 draws=2"));
        prng_trace_first = 1;
        prng_trace_last = 0;
    }
    /* In one of the client's own scopes (its render pass): the word it found, no swap. */
    {
        test_prng_scope_value = VIEW_UI_RENDER;
        const uint64_t calls = prng_calls[0];
        prng_effect(NULL, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0);
        assert(test_prng_seen == 0x1234 && test_prng_word != 0x1234 && prng_calls[0] == calls);
        test_prng_word = 0x1234;
        test_prng_scope_value = VIEW_UI_NONE;
    }
    /* Nested: the inner call takes its own private word and gives the outer one back. */
    test_prng_nest = 1;
    prng_effect(NULL, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0);
    assert(test_prng_word == 0x1234 && prng_calls[0] == 8);
    /* The combat check alike. */
    prng_combat(NULL);
    assert(test_prng_word == 0x1234 && prng_calls[1] == 1 && prng_drew[1] == 1 && prng_draws[1] == 1);
    /* An exception through the call: the caller's word back, counted (the gate stops at the tick check). */
    test_prng_throw = 1;
    assert(test_prng_throwing() && test_prng_word == 0x1234 && prng_failures == 1);
    test_prng_throw = 0;
    assert(!prng_check() && !strcmp(prng_check_why, "exception"));
    prng_failures = 0;
    prng_check_why = "-";
    /* Pass-through: boot frames, not installed, another thread draw on the caller's word. */
    boot_phase = 2;
    prng_combat(NULL);
    assert(test_prng_word != 0x1234);
    test_prng_word = 0x1234;
    boot_phase = 3;
    prng_installed = 0;
    prng_combat(NULL);
    assert(test_prng_word != 0x1234);
    test_prng_word = 0x1234;
    prng_installed = 1;
    {
        HANDLE t = CreateThread(NULL, 0, test_prng_foreign, NULL, 0, NULL);
        assert(t);
        WaitForSingleObject(t, 2000);
        CloseHandle(t);
    }
    assert(prng_foreign == 1 && prng_calls[1] == 1);
    {
        char out[384];
        assert(prng_status(out, sizeof(out)) > 0 && strstr(out, "effect=9/9/18 combat=1/1/1 foreign=1"));
    }
    /* Outside admitted frames (the load) an effect passes through on the caller's word, inside the runtime IDs' load-effect
     * bracket (rid_load_effect_depth: 1 in the call, 0 after, also through an exception); nothing counted. */
    boot_phase = 2;
    test_prng_depth_seen = 0;
    test_prng_word = 0x1234;
    assert(test_prng_effect_at_site((void *)(uintptr_t)0x100, 5) == 0x105 && test_prng_seen == 0x1234 &&
           test_prng_word != 0x1234 && test_prng_depth_seen == 1 && !rid_load_effect_depth &&
           prng_calls[0] == 9);
    test_prng_word = 0x1234;
    test_prng_throw = 1;
    assert(test_prng_throwing() && !rid_load_effect_depth && prng_failures == 0);
    test_prng_throw = 0;
    test_prng_word = 0x1234;
    boot_phase = 3;
    /* a player with no music pick in mode 4 or 5: the check is left out, nothing is called and no word is swapped */
    {
        const unsigned calls = test_prng_calls;
        const uint64_t combats = prng_calls[1], word = test_prng_word;
        prng_unpicked_test = test_prng_unpicked_yes;
        prng_combat((void *)(uintptr_t)0x1000);
        assert(test_prng_calls == calls && prng_calls[1] == combats && test_prng_word == word &&
               prng_unpicked == 1);
        prng_unpicked_test = NULL;
        char out[384];
        assert(prng_status(out, sizeof(out)) > 0 && strstr(out, " unpicked=1"));
    }
    /* Arming refuses after the first tick. */
    prng_installed = 0;
    stats.issued = 7;
    boot_phase = 0;
    assert(!prng_arm() && !strcmp(prng_why, "late"));
    prng_why = "-";
    prng_word_test = NULL;
    prng_effect_original_test = NULL;
    prng_combat_original_test = NULL;
    prng_scope_test = NULL;
    prng_installed = saved_installed;
    prng_effect_tick = UINT64_MAX;
    prng_effect_key_count = 0;
    memset(prng_calls, 0, sizeof(prng_calls));
    memset(prng_drew, 0, sizeof(prng_drew));
    memset(prng_draws, 0, sizeof(prng_draws));
    prng_foreign = 0;
    stats.issued = saved_issued;
    ui_thread = saved_ui;
    stats.active = saved_active;
    boot_phase = saved_phase;
    puts("presentation RNG: an effect on its call's word (tick, site, owner, ordinal; render scope untouched), the combat check on a private word, the caller's word back (nested, exception), pass-through PASS");
}
static void test_present_rng_image(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos, 1, sizeof(dos), file) == sizeof(dos) && !fseek(file, dos.e_lfanew, SEEK_SET) &&
           fread(&nt, 1, sizeof(nt), file) == sizeof(nt));
    unsigned char *prior = image;
    image = VirtualAlloc(NULL, nt.OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(image);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        IMAGE_SECTION_HEADER section;
        assert(fread(&section, 1, sizeof(section), file) == sizeof(section));
        long next = ftell(file);
        if (section.SizeOfRawData) {
            assert(!fseek(file, section.PointerToRawData, SEEK_SET));
            assert(fread((image + section.VirtualAddress), 1, section.SizeOfRawData, file) ==
                   section.SizeOfRawData);
        }
        assert(!fseek(file, next, SEEK_SET));
    }
    fclose(file);
    assert(prng_pins());
    /* The hull hit's effect: Defensible::vfunc150 calls SpawnEffect at 0x4cf07d; the attacked event's combat check: Object::vfunc126
     * calls 0x70d280 at 0x6d0c4f with the universe player in rcx. */
    {
        int32_t d;
        memcpy(&d, X4P(0x4cf07e), 4);
        assert(X4P(0x4cf07d)[0] == 0xe8 && X4REL(0x4cf082u, d) == 0xd73e00u);
    }
    {
        int32_t d;
        memcpy(&d, X4P(0x6d0c50), 4);
        assert(X4P(0x6d0c4f)[0] == 0xe8 && X4REL(0x6d0c54u, d) == 0x70d280u);
    }
    X4P(0xd73e00 + 0x20)[0] ^= 1;
    assert(!prng_pins());
    X4P(0xd73e00 + 0x20)[0] ^= 1;
    X4P(0x70d280)[0] ^= 1;
    assert(!prng_pins());
    X4P(0x70d280)[0] ^= 1;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("presentation RNG native entries, pins and the two calls verified");
}
