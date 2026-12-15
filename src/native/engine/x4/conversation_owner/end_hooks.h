/* The end call observes the same guest and preserves any other active scope. */
static void cvo_end_look(unsigned char *manager) {
    const cvo_end_fn original = cvo_end_original ? cvo_end_original : (cvo_end_fn)X4P(CVO_END_LOOK);
    const unsigned k = cvo_mode_owner;
    int entered = 0;
    InterlockedIncrement64(&cvo_end_calls);
    const int scope = cvo_end_scope(k, pstk_scope_slot, GetCurrentThreadId() == ui_thread);
    if (scope == 1) {
        InterlockedIncrement64(&cvo_end_inside);
    } else if (scope == 2 && mpp_call_enter(k)) {
        entered = 1;
        InterlockedIncrement64(&cvo_end_scoped);
    } else if (scope) {
        InterlockedIncrement64(&cvo_end_unscoped);
    }
    original(manager);
    if (entered && !mpp_call_leave(k)) {
        InterlockedIncrement64(&cvo_leave_failed);
    }
}
static int cvo_end_pins(void) {
    return cvo_pair_pins(cvo_end_sites, CVO_END_LOOK);
}
static int cvo_end_install(void) {
    int32_t rel[2];
    if (!cvo_mode_page || !cvo_end_pins() || !cvo_pair_reach(cvo_end_sites, 64, rel)) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(cvo_mode_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    cvo_end_fn target = cvo_end_look;
    memset(cvo_mode_page + 64, CVO_PAD, 32);
    memcpy(cvo_mode_page + 64, cvo_mode_jump, sizeof(cvo_mode_jump));
    memcpy(cvo_mode_page + 70, &target, sizeof(target));
    if (!VirtualProtect(cvo_mode_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), cvo_mode_page, PVIEW_PAGE);
    cvo_end_original = NULL;
    return cvo_pair_install(&cvo_end.pair, cvo_end_sites, CVO_END_LOOK, rel);
}
static void cvo_end_restore(void) {
    cvo_pair_restore(&cvo_end.pair, cvo_end_sites, CVO_END_LOOK);
}
static int cvo_end_intact(void) {
    return cvo_pair_intact(&cvo_end.pair, cvo_end_sites);
}
