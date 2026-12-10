/* Pilot present, part: the game plan as this client's own slot is, every pass (C in both builds: the callers
 * pass a slot record, which the Rust shell cannot spell yet; CORE-REQUESTS.md). */

/* Once per tick while presenting: this client's HUD is on foot exactly while its own slot walks. */
static void pres_plan_follow(const pslot_slot *s) {
    if (pres_walk_hud) {
        pres_plan_set(s->seated && s->walking, 1);
    }
}
/* The plan this client's slot is in, told to the UI again although the byte agrees: X4's handlers tell the UI
 * only a plan that changed, and client k's slot is seated from the take without a change X4 saw. So the other
 * plan's handler runs first, then the slot's own, in one scope. Twice: at the first pass that presents and
 * PRES_PLAN_KICK_LATER ticks after it. */
static void pres_plan_kick(const pslot_slot *s, uint64_t tick) {
    unsigned char flag = 0, *presenter;
    const int firstperson = s->seated && s->walking;
    if (!pres_walk_hud || pres_plan_state != 1 || !pres_plan_fn[0] || !pres_plan_fn[1] ||
        pres_plan_kicked >= PRES_PLAN_KICKS || tick < pres_plan_kick_due) {
        return;
    }
    if (!(presenter = pres_plan_presenter(&flag)) || (flag != 0) != (firstperson != 0)) {
        return; /* the follow's business first */
    }
    if (!pres_enter()) {
        return;
    }
    int fault = 0;
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    __try {
        pres_plan_fn[firstperson == 0](presenter);
        pres_plan_fn[firstperson != 0](presenter);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    pres_leave();
    if (fault) {
        InterlockedIncrement64(&pres_plan_faults);
        pres_plan_state = -1;
        return;
    }
    ++pres_plan_kicked;
    pres_plan_kick_due = tick + PRES_PLAN_KICK_LATER;
    InterlockedIncrement64(&pres_plan_kicks);
}
