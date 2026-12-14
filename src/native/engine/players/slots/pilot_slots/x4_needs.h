/* Pilot slots, part: the X4 code the slots rely on, checked before arming, and X4's functions they call. */

/* ---- Pins ---- */

/* The table and the call's bytes: pins.h (both builds: the tests read them by name). */
static int pslot_pins(void) {
    if (!pslot_pins_checked) {
        int ok = !memcmp(X4P(PSLOT_CALL_SITE), pslot_call_bytes, 5);
        if (!ok) {
            pin_failed_rva = PSLOT_CALL_SITE;
        }
        for (unsigned i = 0; ok && i < PSLOT_PIN_COUNT; i++) {
            if (!(ok = hash_ok(X4P(pslot_pin_table[i].rva), pslot_pin_table[i].size,
                               pslot_pin_table[i].sha))) {
                pin_failed_rva = pslot_pin_table[i].rva;
            }
        }
        static void (*const branches[3])(void) = {pslot_player6, pslot_player7, pslot_player10};
        for (unsigned i = 0; ok && i < 3; i++) {
            const unsigned char *t = (const unsigned char *)branches[i];
            ok = !memcmp(X4P(pslot_branches[i].a), pslot_branches[i].pa, pslot_branches[i].a_len) &&
                 !memcmp(X4P(pslot_branches[i].b), pslot_branches[i].pb, pslot_branches[i].b_len) &&
                 !memcmp(t, pslot_branches[i].pa, pslot_branches[i].a_len) &&
                 !memcmp(t + pslot_branches[i].a_len, pslot_branches[i].pb, pslot_branches[i].b_len);
            if (!ok) {
                pin_failed_rva = pslot_branches[i].a;
            }
        }
        for (unsigned i = 0; ok && i < PSLOT_VT_SLOTS; i++) {
            if (!(ok = ((void **)(X4P(PSLOT_VTABLE)))[i] != NULL)) {
                pin_failed_rva = PSLOT_VTABLE + 8 * i;
            }
        }
        pslot_pins_checked = ok ? 1 : -1;
    }
    return pslot_pins_checked == 1;
}

/* ---- X4's functions ---- */

static void pslot_use_image(void) {
    pslot_fn.update = (void (*)(void *, double))(X4P(PSLOT_UPDATE_RVA));
    pslot_fn.upkeep = (void (*)(void *, double))(X4P(0xd97e80));
    pslot_fn.environment = (void (*)(void *, void *, void *))(X4P(0xd98e50));
    pslot_fn.owner = (void (*)(void *, void *, void *, void *))(X4P(0xd9cdb0));
    pslot_fn.change = (void (*)(void *, void *, void *, char))(X4P(0xd98de0));
    pslot_fn.take = (void (*)(void *))(X4P(PSLOT_TAKE_RVA));
    pslot_fn.release = (void (*)(void *))(X4P(PSLOT_RELEASE_RVA));
    static void (*const branches[3])(void) = {pslot_player6, pslot_player7, pslot_player10};
    for (unsigned i = 0; i < 3; i++) {
        pslot_fn.original[i] = X4P(pnat_vf_originals[i]);
        pslot_fn.agent[i] = X4P(pnat_vf_bases[i]);
        pslot_fn.player[i] = (void *)branches[i];
        pslot_player_resume[i] = X4P(pslot_branches[i].resume);
    }
    vps_create = (vps_create_fn)(X4P(VPS_FACTORY));
    vps_rng_word = vps_tls_rng;
}
