/* Pilot present, part: the UI's game plan (cockpit or first person), as this client's own slot is. */

/* ---- Declared ahead: the scope (scope.h) and other modules' parts of it ---- */

static int pres_enter(void);
static void pres_leave(void);
static void scl_present_enter(unsigned char *p1, unsigned k, double now);
static void scl_present_leave(unsigned char *p1); /* presentation/ui/scan_long.h */
static void rsch_view_enter(unsigned k);
static void rsch_view_leave(unsigned k); /* players/factions/research_owner.h */
/* faction_present.h: the slot's own faction in the player faction's place for the length of the scope
 * (factions mode); while it is, fpres_canonical is X4's player faction as the simulation knows it. */
static int fpres_open;
static void *fpres_canonical;
static int fpres_enter(unsigned slot);
static void fpres_leave(void);
/* The simulation's update of a container of slot k's own faction runs with that faction as X4's player
 * faction (fpres_sim_enter): while it does, fpres_sim_slot is k and fpres_sim_saved the simulation's own. */
static unsigned fpres_sim_slot;
static void *fpres_sim_saved;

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
