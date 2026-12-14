/* players/player_gone.h: the four flush calls through the guard, a gone player hands nothing, a present one reaches X4's
 * function with its arguments, the sites by CAS (all or none), refusals, and the 9.00 image's code it rests on. */
static void *test_pgone_player, *test_pgone_objects;
static int test_pgone_calls;
static void test_pgone_original(void *player, void *objects) {
    test_pgone_player = player;
    test_pgone_objects = objects;
    ++test_pgone_calls;
}
static void test_pgone_write_site(unsigned i) {
    unsigned char *p = X4P(pgone_sites[i] - 0x18u);
    memcpy(p, pgone_head, sizeof(pgone_head));
    memcpy(p + 9, "\x48\x8d\x0d\x11\x22\x33\x44", 7);
    memcpy(p + 16, pgone_mid, sizeof(pgone_mid));
    p[24] = 0xe8;
    const int32_t d = pgone_rel_to(i, X4P(PGONE_TARGET));
    memcpy(p + 25, &d, 4);
}
static void test_player_gone(void) {
    unsigned char saved[PGONE_SITES][0x18 + 5];
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        memcpy(saved[i], X4P(pgone_sites[i] - 0x18u), sizeof(saved[i]));
        test_pgone_write_site(i);
    }
    pgone_installed = 0;
    pgone_passed = pgone_skipped = 0;
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        assert(pgone_site_state(i) == 0 && (((uintptr_t)X4P(pgone_sites[i]) + 1) & 15u) <= 12u);
    }
    /* One site that is not the expected code: none is taken. */
    X4P(pgone_sites[2] - 0x18u + 5)[0] ^= 1;
    assert(pgone_site_state(2) == -1 && !pgone_install() && !strcmp(pgone_stage, "site"));
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        assert(pgone_site_state(i) == (i == 2 ? -1 : 0)); /* the others stay X4's */
    }
    X4P(pgone_sites[2] - 0x18u + 5)[0] ^= 1;
    X4P(pgone_sites[1] - 8u)[2] ^= 1;
    assert(pgone_site_state(1) == -1 && !pgone_install());
    X4P(pgone_sites[1] - 8u)[2] ^= 1;
    /* Installed: every call to its stub, every stub a jump into pgone_call. */
    assert(pgone_install() && pgone_installed && pgone_install());
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        assert(pgone_site_state(i) == 1 && pgone_stub(i)[0] == 0xff && pgone_stub(i)[1] == 0x25);
        void *t;
        memcpy(&t, pgone_stub(i) + 6, 8);
        assert(t == (void *)pgone_call);
    }
    assert(pgone_original == (pgone_fn)(void *)X4P(PGONE_TARGET));
    pgone_original = test_pgone_original;
    /* Through a stub as X4's call goes: a present player reaches the function with both arguments; a gone one nothing. */
    uint64_t objects[3] = {1, 2, 3};
    struct {
        uint64_t *begin, *end;
    } list = {objects, objects + 3};
    int player = 7;
    pgone_fn via = (pgone_fn)(void *)pgone_stub(1);
    test_pgone_calls = 0;
    via(&player, &list);
    assert(test_pgone_calls == 1 && test_pgone_player == &player && test_pgone_objects == &list &&
           pgone_passed == 1 && !pgone_skipped);
    via(NULL, &list);
    via(NULL, NULL);
    assert(test_pgone_calls == 1 && pgone_passed == 1 && pgone_skipped == 2);
    for (unsigned i = 0; i < PGONE_NOTES + 2; i++) {
        via(NULL, &list); /* past the notes: still nothing handed */
    }
    assert(test_pgone_calls == 1 && pgone_skipped == PGONE_NOTES + 4);
    /* A site no longer ours stays as it is; the others go back. */
    int32_t foreign = 0x01020304;
    memcpy(X4P(pgone_sites[3]) + 1, &foreign, 4);
    assert(pgone_site_state(3) == -1 && !pgone_remove() && pgone_installed);
    for (unsigned i = 0; i < 3; i++) {
        assert(pgone_site_state(i) == 0);
    }
    const int32_t ours = pgone_rel_to(3, pgone_stub(3));
    memcpy(X4P(pgone_sites[3]) + 1, &ours, 4);
    assert(pgone_remove() && !pgone_installed);
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        assert(pgone_site_state(i) == 0);
        memcpy(X4P(pgone_sites[i] - 0x18u), saved[i], sizeof(saved[i]));
    }
    {
        char text[1024];
        assert(mt_status(text, sizeof(text)) > 0 && strstr(text, " player_gone=removed/1/8"));
    }
    pgone_original = NULL;
    pgone_passed = pgone_skipped = 0;
    pgone_stage = "idle";
    puts("player gone: the four flushes through the guard, a gone player hands nothing, sites all or none, refusals PASS");
}
static void test_player_gone_image(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos, 1, sizeof(dos), file) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           dos.e_lfanew > 0 && dos.e_lfanew < 4096);
    assert(!fseek(file, dos.e_lfanew, SEEK_SET) && fread(&nt, 1, sizeof(nt), file) == sizeof(nt));
    unsigned char *prior = image;
    image = VirtualAlloc(NULL, nt.OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(image);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        IMAGE_SECTION_HEADER section;
        assert(fread(&section, 1, sizeof(section), file) == sizeof(section));
        long next = ftell(file);
        assert(section.VirtualAddress <= nt.OptionalHeader.SizeOfImage &&
               section.SizeOfRawData <= nt.OptionalHeader.SizeOfImage - section.VirtualAddress);
        if (section.SizeOfRawData) {
            assert(!fseek(file, section.PointerToRawData, SEEK_SET));
            assert(fread((image + section.VirtualAddress), 1, section.SizeOfRawData, file) ==
                   section.SizeOfRawData);
        }
        assert(!fseek(file, next, SEEK_SET));
    }
    fclose(file);
    unsigned char *prior_stubs = pgone_stubs;
    pgone_stubs = NULL;
    /* The four calls as X4 has them, each with *(g_Universe+0x230); each rel32 inside one 16-byte block for the CAS. */
    for (unsigned i = 0; i < PGONE_SITES; i++) {
        assert(pgone_site_state(i) == 0 && ((uintptr_t)(X4P(pgone_sites[i]) + 1 - image) & 15u) <= 12u);
    }
    /* The teardown: 0x9ec1d0 calls 0x8d5090(g_Universe), which clears the singleton (mov [rbp+0x230],r12) and then updates
     * the objects still there twice (0x8e7c90); 0x719e90 keeps its player in r14 and reads +0x6db0 without a check. */
    int32_t d;
    memcpy(&d, X4P(0x9ecc58), 4);
    assert(!memcmp(X4P(0x9ecc55), "\x48\x8b\x0d", 3) && X4REL(0x9ecc5cu, d) == 0x3d198f8u);
    memcpy(&d, X4P(0x9ecc62), 4);
    assert(X4P(0x9ecc61)[0] == 0xe8 && X4REL(0x9ecc66u, d) == 0x8d5090u);
    assert(!memcmp(X4P(0x8d5152), "\x4c\x89\xa5\x30\x02\x00\x00", 7));
    memcpy(&d, X4P(0x8d52a7), 4);
    assert(X4P(0x8d52a6)[0] == 0xe8 && X4REL(0x8d52abu, d) == 0x8e7c90u);
    memcpy(&d, X4P(0x8d52b4), 4);
    assert(X4P(0x8d52b3)[0] == 0xe8 && X4REL(0x8d52b8u, d) == 0x8e7c90u);
    assert(!memcmp(X4P(0x719e9e), "\x4c\x8b\xf1", 3) &&
           !memcmp(X4P(0x719f77), "\x49\x39\x86\xb0\x6d\x00\x00", 7));
    /* Tampering before a call or in it refuses. */
    X4P(pgone_sites[0] - 0x10u)[0] ^= 1;
    assert(pgone_site_state(0) == -1);
    X4P(pgone_sites[0] - 0x10u)[0] ^= 1;
    X4P(pgone_sites[3] + 2)[0] ^= 1;
    assert(pgone_site_state(3) == -1);
    X4P(pgone_sites[3] + 2)[0] ^= 1;
    assert(pgone_site_state(3) == 0);
    leave_pin = 0;
    assert(leave_pinned());
    leave_pin = 0; /* session/leave.h: the game client, its module and the module's state in X4's code */
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    pgone_stubs = prior_stubs;
    puts("player gone: the four flush calls, the teardown's singleton clear and updates, 0x719e90's unchecked read verified");
}
