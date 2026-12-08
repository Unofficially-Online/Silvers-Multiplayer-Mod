/* Pilot present, part: the HUD's place: the UI anchor follows the scope, or X4 connects it to the room. */

/* ---- The HUD's place ---- */

/* Under the player (camera_anchor_scene in a save, or the player itself when the ship has no room) or in
 * the room: the anchor follows the scope without a connection. */
static int pres_anchor_placed(unsigned char *universe, const pslot_slot *s) {
    for (unsigned i = 0; i < 2; i++) {
        unsigned char *at = NULL;
        if (!read_local(universe + PRES_UI_ANCHOR + 8 * i, &at, 8) || !at) {
            continue;
        }
        for (unsigned step = 0; at && step < 4; step++) {
            if (!read_local(at + PRES_PARENT, &at, 8)) {
                break;
            }
            if (at == pslot_at(s) || (at && at == pslot_p1)) {
                return 1;
            }
        }
    }
    return 0;
}
/* In the pass: X4 moved it back for slot 1's player. The caller is outside any scope. */
static int pres_anchor_check(void) {
    pslot_slot *s = &pslots[pres_slot];
    unsigned char *universe = NULL;
    if (!pres_hud || !read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) || !universe ||
        pres_anchor_placed(universe, s)) {
        return 1;
    }
    if (!pres_enter()) {
        return 1; /* the next pass */
    }
    int fault = 0;
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    __try {
        pres_fn.anchors(universe);
        InterlockedIncrement64(&pres_anchor_moves);
        pres_anchor_moved = 1;
    } __except (pres_fault_filter(GetExceptionInformation(), "anchors")) {
        fault = 1;
        InterlockedIncrement64(&pres_faults);
    }
    pres_rng_back(rng, word);
    pres_leave();
    return !fault;
}
/* The HUD's place back with the canonical player (the end of presenting, or the slot's ship died). */
static void pres_anchor_home(void) {
    if (!pres_anchor_moved) {
        return;
    }
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    unsigned char *universe = NULL;
    pres_anchor_moved = 0;
    __try {
        if (read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) && universe) {
            pres_fn.anchors(universe);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        InterlockedIncrement64(&pres_faults);
    }
    pres_rng_back(rng, word);
}
