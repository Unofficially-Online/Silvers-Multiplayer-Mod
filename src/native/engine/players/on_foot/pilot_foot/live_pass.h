/* Pilot foot, part: K1: every live pass. */

/* ---- K1: every live pass ---- */

/* This client's contexts, keys and UI as its own slot wants them. */
static void pfoot_k1_reconcile(void) {
    if (!pfoot_k1() || !pnat_base) {
        return;
    }
    unsigned char flight = *(volatile unsigned char *)(X4B(pnat_base, 0x2f4b829u)),
                  walking = *(volatile unsigned char *)(X4B(pnat_base, PFOOT_FP_REQUESTED));
    const int own = pfoot_own_seated();
    volatile unsigned char *enabled = (volatile unsigned char *)(X4B(pnat_base, PFOOT_CONTROLS_ENABLED));
    /* An open edge this client's own slot made true meanwhile: its own now, recorded. */
    if (pfoot_k1_held > 0 && !own) {
        (void)pstk_record_event(PSTK_SPACE, 8, 0u);
        pfoot_k1_held = 0;
    } else if (pfoot_k1_held < 0 && own) {
        (void)pstk_record_event(PSTK_SPACE, 8, 1u);
        pfoot_k1_held = 0;
    }
    /* The controls' enabled byte as this client's own slot has it, before X4's refresh reads it. Slot 1
     * seated with X4's own PlayerController has it set, only while this window is active (cursor capture). */
    const int canon = pstk_capture_slot < 2 && own && pfoot_state == PFOOT_SEATED && pnat_fn.controller &&
                      pnat_fn.controller(X4B(pnat_base, PNAT_CONTROLLER_KEY)) == (void *)pnat_controller &&
                      pstk_focused();
    if (own && !*enabled && (pfoot_k1_held > 0 || pstk_capture_slot >= 2 || canon)) {
        *enabled = 1;
        InterlockedIncrement64(&pfoot_k1_enabled);
    } else if (!own && *enabled && pfoot_k1_held < 0 &&
               !(pstk_capture_slot < 2 && pfoot_seated_off_controls())) {
        *enabled = 0;
        InterlockedIncrement64(&pfoot_k1_enabled);
    }
    /* X4's "contexts requested" byte turned against an open edge, so that X4's refresh acts. */
    {
        volatile unsigned char *requested = (volatile unsigned char *)(X4B(pnat_base, 0x2f4b829u));
        if (pfoot_k1_held > 0 && own && *requested) {
            *requested = 0;
            InterlockedIncrement64(&pfoot_k1_turned);
        } else if (pfoot_k1_held < 0 && !own && !*requested) {
            *requested = 1;
            InterlockedIncrement64(&pfoot_k1_turned);
        }
    }
    { /* a client of slot 2..N: the refresh counts without the canonical player's eject (pfoot_canon_lock) */
        volatile uint32_t *share = (volatile uint32_t *)(X4B(pnat_base, 0x2f4b7e4u));
        const uint32_t was = *share;
        const int lock = pstk_capture_slot >= 2 && was && pfoot_canon_lock();
        if (lock) {
            *share = was - 1u;
            InterlockedIncrement64(&pfoot_k1_unlocked);
        }
        pnat_fn.refresh((char)own);
        if (lock) {
            *share = was;
        }
    }
    pfoot_k1_manager(); /* every client: the UI's manager follows this process's own player */
    pfoot_k1_undock(); /* every client: the UNDOCK key's context by this client's own player */
    if (pstk_capture_slot < 2) { /* client 1: the walking contexts are X4's own player's, X4's business */
        if (*(volatile unsigned char *)(X4B(pnat_base, 0x2f4b829u)) != flight) {
            InterlockedIncrement64(&pfoot_k1_fixed);
        }
        pfoot_k1_ui(); /* ...the UI's half is put right after another slot's edge (pfoot_k1_ui) */
        pres_plan_canon(); /* ...and its game plan (players/slots/pilot_present.h) */
        return;
    }
    if (pfoot_fp_refresh) {
        const char walks = (char)pfoot_own_walking();
        volatile uint32_t *count = (volatile uint32_t *)(X4B(pnat_base, PFOOT_COUNTER));
        const uint32_t was = *count;
        const int seat = walks && was && pfslot_canon_seated();
        if (seat) {
            *count = was - 1u;
            InterlockedIncrement64(&pfoot_k1_unseated);
        }
        pfoot_fp_refresh(walks);
        if (seat) {
            *count = was;
        }
    }
    if (*(volatile unsigned char *)(X4B(pnat_base, 0x2f4b829u)) != flight ||
        *(volatile unsigned char *)(X4B(pnat_base, PFOOT_FP_REQUESTED)) != walking) {
        InterlockedIncrement64(&pfoot_k1_fixed);
    }
    pfoot_k1_getup();
    pfoot_k1_ui();
}
