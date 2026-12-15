/* Perturb each checked site in the mapped WM_SIZE fixture. */
static unsigned char *test_minimize_pause(void) {
    return X4P(0x12af3a6u);
}
static void test_minimize_sites(unsigned char *site, unsigned char *pause) {
    /* Wrong message, handler, reason, store destination, branch or continuation. */
    unsigned char *other[] = {X4P(0x12af427u), X4P(0x12af40cu), site - 17, site - 11, site - 5,   site,
                              site + 1,        pause + 2,       pause + 6, pause + 9, pause + 13, pause + 14};
    for (unsigned i = 0; i < sizeof(other) / sizeof(*other); i++) {
        *other[i] ^= 1;
        assert(!minimize_arm() && !minimize_installed);
        *other[i] ^= 1;
    }
}
static void test_minimize_destination(unsigned char *site, unsigned char *pause) {
    int32_t disp;
    memcpy(&disp, site + 1, 4);
    assert(site[0] == 0xe9 && site + 5 + disp == pause + 14);
}
