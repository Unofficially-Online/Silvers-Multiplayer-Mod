/* Pilot slots, part: X4 ends a slot's PlayerController at a docking; the destructor then runs in the slot's
 * scope. Its state: hud_state.h; the site's install: c_kept_hooks.h. */

/* ---- A slot's ship docks ---- */

static void pslot_ctl_end_call(pslot_ctl_end_fn original, void *controller) {
    void *const was = pslot_ending;
    const DWORD was_thread = pslot_ending_thread;
    pslot_ending = controller;
    pslot_ending_thread = GetCurrentThreadId();
    original(controller);
    pslot_ending = was;
    pslot_ending_thread = was_thread;
}
__attribute__((noinline)) static void pslot_ctl_end(void *controller) {
    const pslot_ctl_end_fn original =
            pslot_ctl_end_original ? pslot_ctl_end_original
                                   : (pslot_ctl_end_fn)(void *)(pslot_page + PSLOT_CTL_END_TRAMPOLINE);
    const unsigned k = pslot_of(controller);
    if (!k || !pslots[k].seated || pslot_own_release) {
        pslot_ctl_end_call(original, controller);
        return;
    }
    pslot_slot *s = &pslots[k];
    /* already inside its scope: X4's docking reached from the slot's own Move (pilot_foot_body) */
    if (pstk_scope_slot == k) {
        pslot_ctl_end_call(original, controller);
        s->controller = NULL;
        s->docked = 1;
        s->dock_checked = 0;
        InterlockedIncrement64(&pslot_ctl_ends_inside);
        return;
    }
    const int scoped = pslot_enter(k);
    pslot_ctl_end_call(original, controller);
    s->controller = NULL;
    s->docked = 1;
    s->dock_checked = 0;
    if (scoped) {
        InterlockedIncrement64(&pslot_ctl_ends_scoped);
        if (!pslot_leave(k)) {
            pslot_async("ctl_end_leave");
        }
    } else {
        InterlockedIncrement64(&pslot_ctl_ends_plain);
    }
}
