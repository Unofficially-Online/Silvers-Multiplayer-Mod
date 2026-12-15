/* The reset and blur sites in a disposable mapping of the pinned image. */
static void test_hown_camera_image(unsigned char *m) {
    /* The two instructions share one patch block. The following call must reset the cockpit. */
    assert(hash_ok(X4B(m, HOWN_JUDGE), HOWN_JUDGE_SIZE, HOWN_JUDGE_SHA));
    assert(!memcmp(X4B(m, HOWN_JUDGE_SITE), hown_judge_head, HOWN_JUDGE_SITE_SIZE) &&
           ((HOWN_JUDGE_SITE + HOWN_JUDGE_SITE_SIZE - 1u) & ~15u) == (HOWN_JUDGE_SITE & ~15u) &&
           HOWN_JUDGE_SITE + HOWN_JUDGE_SITE_SIZE == HOWN_JUDGE_CALL);
    {
        int32_t rel;
        assert(X4B(m, HOWN_JUDGE_CALL)[0] == 0xe8);
        memcpy(&rel, X4B(m, HOWN_JUDGE_CALL) + 1, 4);
        assert(X4REL(HOWN_JUDGE_CALL + 5u, rel) == HOWN_JUDGE_RESET);
    }
    assert(!memcmp(X4B(m, 0x711442u), "\x4c\x8b\xf9", 3) &&
           !memcmp(X4B(m, HOWN_JUDGE_AFTER), "\x49\x8b\xcf",
                   3)); /* mov r15,rcx; after the call: mov rcx,r15 */
    /* Both conditional jumps must land immediately after the reset call. */
    assert(HOWN_JUDGE_AFTER == HOWN_JUDGE_CALL + 5u && HOWN_JUDGE_RESUME_SKIP == 7u);
    assert(X4B(m, 0x713075u)[0] == 0x75 && 0x713077u + X4B(m, 0x713076u)[0] == HOWN_JUDGE_AFTER);
    assert(X4B(m, 0x713083u)[0] == 0x75 && 0x713085u + X4B(m, 0x713084u)[0] == HOWN_JUDGE_AFTER);
    /* the check reads the camera's mode, the cutscene's camera, the anchor, then the rule 0x9fa960 */
    {
        int32_t rel;
        assert(X4B(m, 0x71306eu)[0] == 0xe8);
        memcpy(&rel, X4B(m, 0x71306eu) + 1, 4);
        assert(X4REL(0x713073u, rel) == 0x9fa960u);
    }
    assert(!memcmp(X4B(m, 0x713037u), "\x41\x83\xb8\x68\x08\x00\x00\x00", 8) &&
           !memcmp(X4B(m, 0x713062u), "\x49\x8b\x90\x70\x07\x00\x00", 7));
    /* Check the blur block's branches, lookups and stores. */
    hown_blur_why = "-";
    assert(hown_blur_image_ok(m) && !strcmp(hown_blur_why, "-"));
    {
        static const uint32_t calls[4][2] = {{0x7114e1u, 0x9fc550u},
                                             {0x71151bu, 0xea7600u},
                                             {0x711639u, 0x9fc6f0u},
                                             {0x711772u, 0x5ef060u}};
        for (unsigned i = 0; i < 4; i++) {
            int32_t rel;
            assert(X4B(m, calls[i][0])[0] == 0xe8);
            memcpy(&rel, X4B(m, calls[i][0]) + 1, 4);
            assert(X4REL(calls[i][0] + 5u, rel) == calls[i][1]);
        }
    }
    /* a changed site or store is refused (a copy of the bytes, put back) */
    {
        unsigned char was = X4B(m, 0x71177bu)[3];
        X4B(m, 0x71177bu)[3] = 0x0d;
        assert(!hown_blur_image_ok(m) && !strcmp(hown_blur_why, "stores"));
        X4B(m, 0x71177bu)[3] = was;
        was = X4B(m, HOWN_BLUR_SITE)[0];
        X4B(m, HOWN_BLUR_SITE)[0] = 0xe8;
        assert(!hown_blur_image_ok(m) && !strcmp(hown_blur_why, "site"));
        X4B(m, HOWN_BLUR_SITE)[0] = was;
        assert(hown_blur_image_ok(m));
        hown_blur_why = "-";
    }
}
