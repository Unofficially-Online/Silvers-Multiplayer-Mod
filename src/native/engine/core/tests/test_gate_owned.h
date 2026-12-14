/* gate.c part 8, the sites the gate owns (gate_sites_owned, gate_sites_unowned), on a zeroed image of 9.00's
 * size: with nothing installed and the gate's own words in place every term holds; a broken term fails both,
 * and of two broken terms the earlier one in the list names itself. Each case puts back what it set. */
#define TEST_OWNED_PATH_WORD 15681040u /* the pathing release's 16 bytes */
#define TEST_OWNED_PAUSE 16397058u     /* FrameTick's 2-byte nop */
#define TEST_OWNED_DT 112065632u       /* the fixed dt */
#define TEST_OWNED_HELD 112065624u     /* a byte that stays 0 */
static void test_gate_owned_expect(const char *text) {
    const char *why = gate_sites_unowned();
    if (text ? !why || strcmp(why, text) : why != NULL) {
        printf("gate owned: expected %s, got %s\n", text ? text : "(all owned)", why ? why : "(all owned)");
    }
    assert(text ? why && !strcmp(why, text) && !gate_sites_owned() : !why && gate_sites_owned());
}
static void test_gate_owned(void) {
    unsigned char *const prior_image = image;
    const unsigned prior_build = x4_build;
    const uint64_t prior_word = patched_word;
    const unsigned __int128 prior_path = path_patched;
    const int prior_path_installed = path_installed, prior_cr = cr_patched;
    unsigned char *copy = VirtualAlloc(NULL, FP_VIEW_IMAGE_SPAN, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(copy);
    image = copy;
    x4_build = 0;
    patched_word = 1234567890123456789ull;
    memcpy(image + WORD_RVA, &patched_word, sizeof(patched_word));
    const uint16_t pause = 36966u; /* 66 90 */
    memcpy(image + TEST_OWNED_PAUSE, &pause, sizeof(pause));
    const double dt = gate_tick_dt(), speed = 1.0;
    memcpy(image + TEST_OWNED_DT, &dt, sizeof(dt));
    memcpy(image + SPEED_RVA, &speed, sizeof(speed));
    test_gate_owned_expect(NULL);

    image[WORD_RVA + 3] ^= 1u; /* the frame call's word, the first term */
    test_gate_owned_expect("*(uint64_t*)(image+WORD_RVA)!=patched_word");
    image[WORD_RVA + 3] ^= 1u;
    path_installed = 1; /* the pathing release: its 16 bytes are not ours */
    path_patched = 77u;
    test_gate_owned_expect("(path_installed && *(unsigned __int128*)(image+0xef4610)!=path_patched)");
    memcpy(image + TEST_OWNED_PATH_WORD, &path_patched, sizeof(path_patched));
    test_gate_owned_expect(NULL);
    cr_patched = 1; /* a module's own test: its site holds no jump */
    test_gate_owned_expect("!cr_owned()");
    path_patched = 78u; /* an earlier term wins */
    test_gate_owned_expect("(path_installed && *(unsigned __int128*)(image+0xef4610)!=path_patched)");
    path_patched = 77u;
    cr_patched = prior_cr;
    test_gate_owned_expect(NULL);

    image[SPEED_RVA] ^= 1u; /* the speed word */
    test_gate_owned_expect("!seta_speed_ok()");
    image[SPEED_RVA] ^= 1u;
    image[TEST_OWNED_PAUSE] ^= 1u;
    test_gate_owned_expect("*(unsigned short*)(image+0xfa3302)!=0x9066");
    image[TEST_OWNED_PAUSE] ^= 1u;
    image[TEST_OWNED_DT + 7] ^= 1u;
    test_gate_owned_expect("*(double*)(image+0x6adfc60)!=gate_tick_dt()");
    image[TEST_OWNED_DT + 7] ^= 1u;
    image[TEST_OWNED_HELD] = 1u; /* the last term */
    test_gate_owned_expect("*(unsigned char*)(image+0x6adfc58)");
    image[TEST_OWNED_PAUSE] ^= 1u; /* the earlier of the last two */
    test_gate_owned_expect("*(unsigned short*)(image+0xfa3302)!=0x9066");

    path_installed = prior_path_installed;
    path_patched = prior_path;
    patched_word = prior_word;
    image = prior_image;
    x4_build = prior_build;
    VirtualFree(copy, 0, MEM_RELEASE);
    printf("gate owned sites: every term on a clean image, the first broken term by its text PASS\n");
}
