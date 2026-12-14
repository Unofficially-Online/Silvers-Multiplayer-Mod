/* Pilot present, part: the game plan at the end of presenting, and client 1's own. */

/* The end of presenting: the byte as it was before the first change, as X4's own player. */
static void pres_plan_home(void) {
    if (pres_plan_first >= 0) {
        pres_plan_set(pres_plan_first, 0);
    }
    pres_plan_first = -1;
    pres_plan_kicked = 0;
    pres_plan_kick_due = 0;
}
/* Client 1's game plan: a slot 2..N's seat and suit changes run X4's sit-down handler on this process's one
 * UI too. Every live pass on client 1 (pilot_foot.h's reconcile) sets the plan X4's own player is in, through
 * X4's own handler: walking with no control position, or seated. In between the plan is X4's. */
static void pres_plan_canon(void) {
    unsigned char flag = 0, *presenter;
    int position = 0, none = 0;
    if (stats.slot != 1 || pres_plan_state != 1 || !pres_plan_fn[0] || !pres_plan_fn[1] || !pfoot_armed ||
        pstk_scope_slot || !pslot_p1 || !pnat_base) {
        return;
    }
    if (!read_local(pslot_p1 + PEYE_POSITION, &position, 4) ||
        !read_local(X4B(pnat_base, PEYE_POSITION_NONE), &none, 4)) {
        return;
    }
    const int walks = pfoot_state == PFOOT_WALKING && position == none,
              sits = (pfoot_state == PFOOT_SEATED || pfoot_state == PFOOT_DOCKED ||
                      pfoot_state == PFOOT_POST) &&
                     position != none;
    if (!walks && !sits) {
        return;
    }
    if (!(presenter = pres_plan_presenter(&flag))) {
        InterlockedIncrement64(&pres_plan_unreadable);
        return;
    }
    if ((flag != 0) == walks) {
        return;
    }
    int fault = 0;
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    __try {
        pres_plan_fn[walks](presenter);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    if (fault) {
        InterlockedIncrement64(&pres_plan_faults);
        pres_plan_state = -1;
        return;
    }
    InterlockedIncrement64(&pres_plan_changes);
}
