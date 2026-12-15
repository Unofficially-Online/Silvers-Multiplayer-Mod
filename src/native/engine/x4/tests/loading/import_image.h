static void test_lkey_pin_refusals(void) {
    assert(lkey_pins());
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        assert((lkey_rva[i] & ~15u) ==
               ((lkey_rva[i] + 4u) & ~15u)); /* one aligned 16-byte block: one exchange */
        assert(((uintptr_t)X4P(lkey_rva[i]) & 15u) + 5u <= 16u); /* also at its address in this image */
        const unsigned at[] = {lkey_rva[i], lkey_rva[i] + 4u, lkey_rva[i] + lkey_pin_len[i] - 1u};
        for (unsigned k = 0; k < 3; k++) {
            X4P(at[k])[0] ^= 1;
            assert(!lkey_pins() && !strncmp(lkey_why_text, "pins:", 5) &&
                   strstr(lkey_why_text, lkey_kind_name[i]));
            X4P(at[k])[0] ^= 1;
        }
    }
}
static void test_lkey_trampolines(const unsigned char before[LKEY_SITES][0x40]) {
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        assert(X4P(lkey_rva[i])[0] == 0xe9 && !memcmp(X4P(lkey_rva[i]) + 5, before[i] + 5, 0x40 - 5));
        assert(!memcmp(lkey_page + LKEY_PAGE_TRAMPOLINE(i), lkey_pin[i], lkey_head[i]));
        void *back = NULL;
        memcpy(&back, lkey_page + LKEY_PAGE_TRAMPOLINE(i) + lkey_head[i] + 2, 8);
        assert(back == (void *)(X4P(lkey_rva[i]) + lkey_head[i]));
        /* another module's pin of the prologue reads X4's bytes: hash_ok's view and view_as_original */
        unsigned char copy[0x40];
        memcpy(copy, X4P(lkey_rva[i]), 0x40);
        assert(fp_patch_overlaps(X4P(lkey_rva[i]), 0x40));
        fp_patch_view(X4P(lkey_rva[i]), copy, 0x40);
        assert(!memcmp(copy, before[i], 0x40));
        memset(copy, 0, sizeof(copy));
        assert(view_as_original(image, lkey_rva[i], 0x1d, copy) &&
               !memcmp(copy, before[i], 0x1d)); /* up to the view's call 0x3d567d */
    }
    assert(!fp_patch_overlaps(X4P(LKEY_ATTENTION + 5u), 8));
}
static void test_lkey_mapped_entries(void) {
    { /* X4's calls of the entries land in the hooks: keyed while loading, the thread's word back */
        static unsigned char npc[0x20];
        *(uint64_t *)(npc + 8) = 0x10001;
        stats.active = 1;
        boot_mode = 1;
        boot_phase = 2;
        lkey_import_test = test_lkey_import;
        lkey_attention_test = test_lkey_attention;
        lstr_word_test = &test_lkey_word;
        test_lkey_reset();
        test_lkey_word = 0x1111;
        test_lkey_child = NULL;
        assert(((lkey_attention_fn)(void *)X4P(LKEY_ATTENTION))(npc, 11, NULL, NULL) == 0x77);
        assert(test_lkey_seen[0] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_ATTENTION, 0x20001, 11, 0) &&
               test_lkey_word == 0x1111 && lkey_counts.nrows == 1);
        void *holder = NULL;
        test_lkey_component = npc;
        test_lkey_n = 0;
        assert(((lkey_import_fn)(void *)X4P(LKEY_IMPORT))(NULL, &holder, NULL, NULL, 0x55) == &holder &&
               holder == npc);
        assert(test_lkey_seen[0] == lockstep_seed(LKEY_DOMAIN, 0, LKEY_KIND_IMPORT, 0, 0, 1) &&
               test_lkey_word == 0x1111 && lkey_counts.nrows == 2 && lkey_counts.rows[1].key == 0x20001);
        lkey_import_test = NULL;
        lkey_attention_test = NULL;
        lstr_word_test = NULL;
    }
}
static void test_lkey_view_order(const unsigned char before[LKEY_SITES][0x40]) {
    /* Check both installation orders where the view call overlaps the SetAttention pin. */
    {
        unsigned char *const saved_vpage = view_page;
        const int saved_vmode = view_mode;
        view_page = view_page_near();
        assert(view_page);
        view_mode = VIEW_OBSERVE;
        assert(view_pins() && view_call_state() == 0 && view_install_patches() && view_call_state() == 1);
        assert(lkey_pins() && lkey_arm(LKEY_OBSERVE) == 1 && lkey_installed && lkey_intact() && view_pins() &&
               view_call_state() == 1);
        {
            unsigned char copy[0x1d];
            memset(copy, 0, sizeof(copy));
            assert(view_as_original(image, LKEY_ATTENTION, 0x1d, copy) && !memcmp(copy, before[1], 0x1d));
        }
        lkey_restore();
        assert(!lkey_installed && lkey_pins() && view_call_state() == 1);
        assert(view_remove_patches() && view_call_state() == 0);
        assert(lkey_arm(LKEY_ON) == 1 && view_pins() && view_install_patches() && view_call_state() == 1 &&
               lkey_intact());
        assert(view_remove_patches() && view_call_state() == 0 && lkey_intact());
        lkey_restore();
        assert(!lkey_installed);
        for (unsigned i = 0; i < LKEY_SITES; i++) {
            assert(!memcmp(X4P(lkey_rva[i]), before[i], 0x40));
        }

        VirtualFree(view_page, 0, MEM_RELEASE);
        view_page = saved_vpage;
        view_mode = saved_vmode;
    }
}
/* The real image (9.00 and the hotfix): the pins (each one's change refused), both entries patched
 * by the arming's own code on the mapped image, X4's calls of both entries through the stubs
 * (keyed), the trampolines' bytes, other modules' pins reading X4's bytes (fp_patch_view,
 * view_as_original); restored. */
static void test_load_keys_native_image(const char *path) {
    unsigned char *const prior = image;
    image = test_pmath_map(path);
    test_lkey_pin_refusals();
    const uint32_t active_was = stats.active;
    const int boot_was = boot_mode, phase_was = boot_phase;
    world_identity_entry *prior_ids = world_identities;
    const LONG64 prior_count = world_identity_count;
    const LONG prior_sealed = world_identity_sealed;
    world_identities = VirtualAlloc(NULL, sizeof(world_identity_entry) * WORLD_IDENTITY_CAPACITY,
                                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(world_identities);
    world_identity_count = 0;
    world_identity_sealed = 0;
    assert(world_identity_record(0x10001, 0x20001));
    unsigned char before[LKEY_SITES][0x40];
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        memcpy(before[i], X4P(lkey_rva[i]), 0x40);
    }
    lkey_installed = 0;
    lkey_page = NULL;
    lkey_joiner_test = 0;
    assert(lkey_arm(LKEY_ON) == 1 && lkey_installed && lkey_intact() && lkey_mode == LKEY_ON &&
           lkey_arm(LKEY_ON) == 1);
    test_lkey_trampolines(before);
    test_lkey_mapped_entries();
    X4P(LKEY_ATTENTION + 1)[0] ^= 1;
    assert(!lkey_intact() && !lkey_check());
    X4P(LKEY_ATTENTION + 1)[0] ^= 1;
    assert(lkey_intact() && lkey_check());
    lkey_restore();
    assert(!lkey_installed && lkey_pins() && lkey_mode == LKEY_OFF);
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        assert(!memcmp(X4P(lkey_rva[i]), before[i], 0x40));
    }
    test_lkey_view_order(before);
    test_lkey_reset();
    lkey_why = "off";
    lkey_joiner_test = -1;
    assert(VirtualFree(lkey_page, 0, MEM_RELEASE));
    lkey_page = NULL;
    VirtualFree(world_identities, 0, MEM_RELEASE);
    world_identities = prior_ids;
    world_identity_count = prior_count;
    world_identity_sealed = prior_sealed;
    stats.active = active_was;
    boot_mode = boot_was;
    boot_phase = phase_was;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("pinned native image load keys verified (import and SetAttention entries; armed on the "
           "image, X4's calls keyed "
           "through the stubs, the trampolines, other pins read X4's bytes; restored)\n");
}
