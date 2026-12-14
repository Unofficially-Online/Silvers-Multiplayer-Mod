/* Pilot present, part: the UI's game plan (cockpit or first person), as this client's own slot is. */

/* ---- The game plan ---- */

static unsigned char *pres_plan_presenter(unsigned char *flag) {
    unsigned char *manager = NULL, *presenter = NULL;
    if (!read_local(X4B(pnat_base, PRES_UI_MANAGER), &manager, 8) || !manager ||
        !read_local(manager + 8, &presenter, 8) || !presenter ||
        !read_local(presenter + PRES_PLAN_FLAG, flag, 1)) {
        return NULL;
    }
    return presenter;
}
/* The UI's game plan becomes first person (1) or the cockpit (0) through X4's own handler; scoped: as this
 * client's slot. */
static void pres_plan_set(int firstperson, int scoped) {
    unsigned char flag = 0, *presenter;
    if (pres_plan_state != 1 || !pres_plan_fn[0] || !pres_plan_fn[1]) {
        return;
    }
    if (!(presenter = pres_plan_presenter(&flag))) {
        InterlockedIncrement64(&pres_plan_unreadable);
        return;
    }
    if ((flag != 0) == (firstperson != 0)) {
        return;
    }
    if (scoped && !pres_enter()) {
        return; /* no scope now: the next tick asks again */
    }
    if (pres_plan_first < 0) {
        pres_plan_first = flag != 0;
    }
    int fault = 0;
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    __try {
        pres_plan_fn[firstperson != 0](presenter);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    if (scoped) {
        pres_leave();
    }
    if (fault) {
        InterlockedIncrement64(&pres_plan_faults);
        pres_plan_state = -1;
        return;
    }
    InterlockedIncrement64(&pres_plan_changes);
}
