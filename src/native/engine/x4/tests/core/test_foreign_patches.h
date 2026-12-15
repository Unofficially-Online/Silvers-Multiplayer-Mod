/* Check both supported images. Known bytes must pass, and any other change must fail. */
static int test_foreign_tick_ok(void) {
    static unsigned char tick[2127];
    memcpy(tick, X4P(TICK_RVA), sizeof(tick));
    foreign_unpatch_copy(X4P(TICK_RVA), tick, sizeof(tick));
    return hash_ok(tick, sizeof(tick), "5a966bc940eec10249ced85daf2751984ee5f1a2bfd28889d812831b221519be");
}
/* Restoring the pose must preserve a row the camera wrote during the hold. */
static void test_foreign_walk_hold(void) {
    static __attribute__((aligned(16))) unsigned char cam[0x600];
    const float v[16] = {0.1f,  -0.2f, 0.3f, 1.0f,  0.9f, 0.1f,  0.0f, 0.5f,
                         -0.1f, 0.9f,  0.2f, 0.25f, 0.0f, -0.2f, 0.9f, 0.125f};
    const LONG64 holds = pwcam_holds, lost = pwcam_hold_lost;
    memcpy(cam + PWCAM_LOCAL, v, 64);
    pwcam_hold_enter(cam);
    assert(pwcam_hold_open && pwcam_foreign && pwcam_holds == holds + 1);
    const float *h = (const float *)(cam + PWCAM_LOCAL);
    assert(h[0] == 0.0f && h[1] == 0.0f && h[2] == 0.0f && h[3] == v[3]);
    for (unsigned r = 0; r < 3; r++) {
        for (unsigned c = 0; c < 3; c++) {
            assert(h[4 + 4 * r + c] == (r == c ? 1.0f : 0.0f));
        }
        assert(h[4 + 4 * r + 3] == v[4 + 4 * r + 3]);
    }
    pwcam_hold_leave();
    assert(!pwcam_hold_open && !memcmp(cam + PWCAM_LOCAL, v, 64) && pwcam_hold_lost == lost);
    pwcam_hold_enter(cam);
    ((float *)(cam + PWCAM_LOCAL))[0] = 7.0f; /* X4's control update wrote the position in the scope */
    pwcam_hold_leave();
    assert(pwcam_hold_lost == lost + 1 && ((float *)(cam + PWCAM_LOCAL))[0] == 7.0f &&
           !memcmp(cam + PWCAM_LOCAL + 16, v + 4, 48));
    pwcam_hold_lost = lost;
    pwcam_holds = holds;
    pwcam_foreign = 0;
}
static void test_foreign_patches_image(void) {
    const LONG seen_before = foreign_seen;
    for (unsigned i = 0; i < FOREIGN_PATCH_COUNT; i++) {
        assert(!memcmp(X4P(foreign_patches[i].rva), foreign_patches[i].original, foreign_patches[i].length));
        assert(!foreign_live(i) && !foreign_patch_active(foreign_patches[i].rva));
    }
    assert(hash_ok(X4P(pwcam_pin_table[0].rva), pwcam_pin_table[0].size, pwcam_pin_table[0].sha));
    assert(test_foreign_tick_ok());
    assert(!foreign_overlaps(X4P(0x97a300), 0x1d0));
    for (unsigned i = 0; i < 3; i++) { /* the three sites inside our pins: GetOffset, FrameTick x2 */
        const foreign_patch *p = &foreign_patches[i];
        unsigned char *site = X4P(p->rva);
        const int getoffset = p->rva == FOREIGN_GETOFFSET;
        memcpy(site, p->patched, p->length);
        assert(foreign_live(i) && foreign_patch_active(p->rva));
        assert(getoffset
                       ? hash_ok(X4P(pwcam_pin_table[0].rva), pwcam_pin_table[0].size, pwcam_pin_table[0].sha)
                       : test_foreign_tick_ok());
        assert(foreign_seen & (1L << i));
        if (getoffset) {
            test_foreign_walk_hold();
        }
        site[0] ^= 0x40; /* a third value: not the known patch -> the pin fails as before */
        assert(!foreign_live(i));
        assert(!(getoffset ? hash_ok(X4P(pwcam_pin_table[0].rva), pwcam_pin_table[0].size,
                                     pwcam_pin_table[0].sha)
                           : test_foreign_tick_ok()));
        memcpy(site, p->original, p->length);
        assert(getoffset
                       ? hash_ok(X4P(pwcam_pin_table[0].rva), pwcam_pin_table[0].size, pwcam_pin_table[0].sha)
                       : test_foreign_tick_ok());
    }
    { /* without the patch the scope holds nothing */
        static __attribute__((aligned(16))) unsigned char cam[0x600];
        pwcam_hold_enter(cam);
        assert(!pwcam_hold_open);
    }
    char text[256];
    const int n = foreign_status(text, sizeof(text));
    assert(n >= 3 && strstr(text, "X4_VR:GetOffset@97a41a") &&
           strstr(text, "X4_VR:FrameTick_trackir@fa3507") && strstr(text, "X4_VR:FrameTick_tobii@fa354e"));
    foreign_seen = seen_before;
    puts("Known camera patches, changed bytes and scoped pose restoration PASS");
}
