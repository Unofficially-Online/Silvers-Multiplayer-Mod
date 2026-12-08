/* A player's ship open to its pilot (presentation/ui/ship_open.h): the answer for a seated slot's ship and every other, the
 * six entries swapped and given back, a foreign entry, the tick check, finish(), the status; the pins of this build. */
static unsigned test_sopen_original_calls;
static unsigned char test_sopen_original(void *ship) {
    ++test_sopen_original_calls;
    return ship == (void *)0x1234 ? 1 : 0;
}
static void test_ship_open(void) {
    pslot_slot kept[PILOT_SLOTS + 1];
    memcpy(kept, pslots, sizeof(kept));
    void *saved[SOPEN_VTABLES];
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        memcpy(&saved[i], X4P(sopen_vtables[i]) + SOPEN_SLOT, 8);
    }
    static unsigned char ship2[0x100], ship3[0x100], other[0x100];
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslots[k].seated = 0;
    }
    sopen_original_override = test_sopen_original;
    sopen_calls = sopen_slot_answers = 0;
    test_sopen_original_calls = 0;
    /* nobody seated: X4's answer for every ship */
    assert(!sopen_wrapper(ship2) && sopen_wrapper((void *)0x1234) == 1 && test_sopen_original_calls == 2 &&
           !sopen_slot_answers);
    /* slot 2 and slot 8 seated: their ships open, X4 not asked; another ship, a walking slot's ship: X4's answer */
    pslots[2].seated = 1;
    pslots[2].ship = ship2;
    pslots[PILOT_SLOTS].seated = 1;
    pslots[PILOT_SLOTS].ship = ship3;
    pslots[3].seated = 0;
    pslots[3].ship = other;
    assert(sopen_slot_of(ship2) == 2 && sopen_slot_of(ship3) == PILOT_SLOTS && !sopen_slot_of(other) &&
           !sopen_slot_of(NULL));
    assert(sopen_wrapper(ship2) == 1 && sopen_wrapper(ship3) == 1 && !sopen_wrapper(other) &&
           test_sopen_original_calls == 3 && sopen_slot_answers == 2 && sopen_calls == 5);
    /* install: every entry X4's first; ours after; the check passes; restore gives them back */
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        void *fn = X4P(SOPEN_FN);
        memcpy(X4P(sopen_vtables[i]) + SOPEN_SLOT, &fn, 8);
    }
    sopen_installed = 0;
    memset(sopen_swapped, 0, sizeof(sopen_swapped));
    assert(sopen_install() && sopen_installed && sopen_owned() && sopen_intact() && sopen_install());
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == (void *)sopen_wrapper);
    }
    /* an entry changed under us: not intact; restore leaves it and gives the rest back */
    *(void **)(X4P(sopen_vtables[4]) + SOPEN_SLOT) = (void *)test_sopen_original;
    assert(!sopen_intact());
    sopen_restore();
    assert(sopen_installed && sopen_swapped[4] && !sopen_swapped[0] &&
           *(void **)(X4P(sopen_vtables[0]) + SOPEN_SLOT) == X4P(SOPEN_FN));
    *(void **)(X4P(sopen_vtables[4]) + SOPEN_SLOT) = (void *)sopen_wrapper;
    sopen_restore();
    assert(!sopen_installed && sopen_intact());
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == X4P(SOPEN_FN));
    }
    /* a foreign entry refuses the install and leaves every entry as it was */
    *(void **)(X4P(sopen_vtables[2]) + SOPEN_SLOT) = (void *)test_sopen_original;
    assert(!sopen_install() && !sopen_installed);
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) ==
               (i == 2 ? (void *)test_sopen_original : (void *)(X4P(SOPEN_FN))));
    }
    *(void **)(X4P(sopen_vtables[2]) + SOPEN_SLOT) = X4P(SOPEN_FN);
    /* the player sound package's tick check names a lost entry; finish() gives the entries back */
    assert(sopen_install() && psnd_installed());
    const char *why_before = psnd_why;
    psnd_why = "-";
    *(void **)(X4P(sopen_vtables[1]) + SOPEN_SLOT) = X4P(SOPEN_FN);
    assert(!psnd_check() && !strcmp(psnd_why, "open_slot_lost"));
    *(void **)(X4P(sopen_vtables[1]) + SOPEN_SLOT) = (void *)sopen_wrapper;
    psnd_why = why_before;
    uint32_t saved_reason = stats.reason, saved_active = stats.active;
    stats.active = 1;
    stats.restored = 1;
    finish(PSND_STOP_REASON);
    assert(!sopen_installed);
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == X4P(SOPEN_FN));
    }
    stats.reason = saved_reason;
    stats.active = saved_active;
    stats.restored = 0;
    /* status */
    char status[64];
    sopen_on = 1;
    assert(sopen_status(status, sizeof(status)) > 0 && !strcmp(status, " open=1/0/5/2"));
    sopen_on = 0;
    assert(!sopen_status(status, 8));
    memcpy(pslots, kept, sizeof(kept));
    sopen_original_override = NULL;
    sopen_calls = sopen_slot_answers = 0;
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        memcpy(X4P(sopen_vtables[i]) + SOPEN_SLOT, &saved[i], 8);
    }
    puts("ship open: seated slot ships open, X4's answer for every other, install/ownership/restore/foreign/tick check/finish/status tests PASS");
}
static void test_ship_open_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    /* the six vtables' slot 1147 hold 0x7dcb00 (the mapper relocates them to the copy) */
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == (void *)(X4P(SOPEN_FN)));
    }
    assert(sopen_pins());
    /* the space suit has its own slot 1147 (not ours) */
    assert(*(void **)(X4P(0x2b789b0u) + SOPEN_SLOT) != (void *)(X4P(SOPEN_FN)));
    /* the occupant check: 0x7dcb00 calls 0x44d680 at 0x7dcb1e */
    int32_t rel;
    memcpy(&rel, X4P(0x7dcb1fu), 4);
    assert(X4P(0x7dcb1eu)[0] == 0xe8 && X4REL(0x7dcb23u, rel) == 0x44d680u);
    X4P(SOPEN_FN + 0x20)[0] ^= 1;
    assert(!sopen_pins());
    X4P(SOPEN_FN + 0x20)[0] ^= 1;
    for (unsigned i = 0; i < 4; i++) {
        X4P(sopen_calls_at[i] + 2)[0] ^= 1;
        assert(!sopen_pins());
        X4P(sopen_calls_at[i] + 2)[0] ^= 1;
        X4P(sopen_users[i].rva + 5)[0] ^= 1;
        assert(!sopen_pins());
        X4P(sopen_users[i].rva + 5)[0] ^= 1;
    }
    assert(sopen_pins());
    sopen_installed = 0;
    memset(sopen_swapped, 0, sizeof(sopen_swapped));
    assert(sopen_install() && sopen_owned());
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == (void *)sopen_wrapper);
    }
    sopen_restore();
    assert(!sopen_installed);
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        assert(*(void **)(X4P(sopen_vtables[i]) + SOPEN_SLOT) == X4P(SOPEN_FN));
    }
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    puts("ship open native: 0x7dcb00 and its four callers pinned (tamper refused), the six ship vtables' slot 1147, install/restore on the copy");
}
