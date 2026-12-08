/* MD media, part: the pin check, the arming, the install in the probe's frame, the restore. */

/* ---- Arm, install, restore ---- */

/* 1 when X4's functions, the action's vtable slot and the UI's four entries are as pinned; checked once. */
static int mdv_pins(void) {
    if (!mdv_pins_checked) {
        void *slot = NULL;
        int ok = hash_ok(X4P(MDV_ACTION), MDV_ACTION_SIZE, MDV_ACTION_SHA) &&
                 hash_ok(X4P(MDV_START), MDV_START_SIZE, MDV_START_SHA) &&
                 hash_ok(X4P(MDV_STOP), MDV_STOP_SIZE, MDV_STOP_SHA) &&
                 hash_ok(X4P(MDV_NOTE_END), MDV_NOTE_END_SIZE, MDV_NOTE_END_SHA) &&
                 hash_ok(X4P(MDV_FIND), MDV_FIND_SIZE, MDV_FIND_SHA) &&
                 hash_ok(X4P(MDV_REMOVE), MDV_REMOVE_SIZE, MDV_REMOVE_SHA) &&
                 hash_ok(X4P(MDV_TARGET), MDV_TARGET_SIZE, MDV_TARGET_SHA) &&
                 hash_ok(X4P(MDV_INTERACTION), MDV_INTERACTION_SIZE, MDV_INTERACTION_SHA) &&
                 hash_ok(X4P(MDV_RAISE), MDV_RAISE_SIZE, MDV_RAISE_SHA) &&
                 read_local(X4P(MDV_ACTION_VTABLE) + MDV_SLOT, &slot, 8) && slot == (void *)(X4P(MDV_ACTION));
        for (unsigned i = 0; ok && i < MDV_UI; i++) {
            ok = hash_ok(X4P(mdv_ui[i].rva), mdv_ui[i].size, mdv_ui[i].sha) &&
                 !memcmp(X4P(mdv_ui[i].rva), mdv_ui[i].head, 6);
        }
        mdv_pins_checked = ok ? 1 : -1;
    }
    return mdv_pins_checked == 1;
}
static int (*mdv_pin)(void) = mdv_pins; /* tests replace it */
/* The action's vtable slot from expected to value by compare-and-swap; 1 when it held expected. */
static int mdv_slot_swap(void *expected, void *value) {
    void **slot = (void **)(X4B(mdv_base, MDV_ACTION_VTABLE) + MDV_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((PVOID volatile *)slot, value, expected);
    VirtualProtect(slot, 8, old, &ignored);
    return actual == expected;
}
/* gate.md_media(1): before the first tick. The call and the vtable slot change in the probe's frame once
 * the slots' near page is there (mdv_frame); until then X4's own way. */
static int mdv_arm(void) {
    if (mdv_armed) {
        return stats.active != 0; /* an identical re-arm after a loading-UI reload */
    }
    if (!image || !stats.active) {
        mdv_why = "not_started";
        return 0;
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread) {
        mdv_why = "late_or_thread";
        return 0;
    }
    if (!mdv_pin()) {
        mdv_why = "pins";
        return 0;
    }
    mdv_base = image;
    mdv_fn.action = (mdv_action_fn)(X4P(MDV_ACTION));
    mdv_fn.make = (mdv_make_fn)(X4P(MDV_MAKE));
    mdv_fn.start = (mdv_start_fn)(X4P(MDV_START));
    mdv_fn.stop = (mdv_stop_fn)(X4P(MDV_STOP));
    mdv_fn.find = (mdv_find_fn)(X4P(MDV_FIND));
    mdv_fn.remove = (mdv_remove_fn)(X4P(MDV_REMOVE));
    mdv_fn.target = (mdv_target_fn)(X4P(MDV_TARGET));
    mdv_fn.now = pnat_time_tls;
    mdv_fn.interaction = (mdv_interaction_fn)(X4P(MDV_INTERACTION));
    mdv_fn.raise = (mdv_raise_fn)(X4P(MDV_RAISE));
    mdv_fn.add = (mdv_add_fn)(X4P(MDV_ADD));
    mdv_conv_pinned = hash_ok(X4P(MDV_CONV_MOVE), MDV_CONV_MOVE_SIZE, MDV_CONV_MOVE_SHA);
    mdv_conv_adds = 0;
    memset(mdv, 0, sizeof(mdv));
    mdv_made = NULL;
    mdv_install_tried = 0;
    mdv_seq = 0;
    mdv_answers = mdv_answers_gone = 0;
    mdv_actions = mdv_started = mdv_replaced = mdv_failed = mdv_interactive = mdv_full = mdv_timeouts =
            mdv_gone = 0;
    mdv_ui_starts = mdv_ui_none = mdv_ui_stops = mdv_ui_releases = mdv_ui_hidden = mdv_ui_shown =
            mdv_hidden_starts = mdv_refills = 0;
    mdv_armed = 1;
    mdv_why = "-";
    return 1;
}
/* One of the UI's four entries: its first six bytes run from the trampoline, the entry jumps to the
 * function here. */
static int mdv_ui_install(unsigned i) {
    static const mdv_lua_fn hooks[MDV_UI] = {mdv_lua_priority, mdv_lua_start, mdv_lua_stop, mdv_lua_release};
    DWORD old, ignored;
    unsigned char *const stub = pslot_page + mdv_ui[i].stub, *const trampoline =
                                                                     pslot_page + mdv_ui[i].trampoline;
    if (memcmp(X4B(pnat_base, mdv_ui[i].rva), mdv_ui[i].head, 6) ||
        !VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    pview_abs_jump(stub, (void *)hooks[i]);
    memcpy(trampoline, mdv_ui[i].head, 6);
    pview_abs_jump(trampoline + 6, X4B(pnat_base, mdv_ui[i].rva) + 6);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(X4B(pnat_base, mdv_ui[i].rva) + 5));
    mdv_ui_patched[i][0] = 0xe9;
    memcpy(mdv_ui_patched[i] + 1, &rel, 4);
    mdv_ui_patched[i][5] = 0x90;
    mdv_ui_original[i] = (mdv_lua_fn)(void *)trampoline;
    if (!pview_cas(mdv_ui[i].rva, mdv_ui[i].head, mdv_ui_patched[i], 6)) {
        return 0;
    }
    mdv_ui_installed[i] = 1;
    return 1;
}
/* Everything of ours back that still holds what we wrote; 1 when nothing is left. */
static int mdv_uninstall(void) {
    for (unsigned i = 0; i < MDV_UI; i++) {
        if (mdv_ui_installed[i] && pview_cas(mdv_ui[i].rva, mdv_ui_patched[i], mdv_ui[i].head, 6)) {
            mdv_ui_installed[i] = 0;
        }
    }
    if (mdv_slot_installed && mdv_slot_swap((void *)mdv_action, (void *)mdv_fn.action)) {
        mdv_slot_installed = 0;
    }
    if (mdv_site_installed && pres_site_uninstall(MDV_MAKE_SITE, MDV_MAKE, mdv_site_patched)) {
        mdv_site_installed = 0;
    }
    if (mdv_conv_installed && pres_site_uninstall(MDV_CONV_SITE, MDV_ADD, mdv_conv_patched)) {
        mdv_conv_installed = 0;
    }
    int left = mdv_slot_installed || mdv_site_installed || mdv_conv_installed;
    for (unsigned i = 0; i < MDV_UI; i++) {
        left |= mdv_ui_installed[i];
    }
    return !left;
}
/* In the probe's frame: the frame thread, outside MD and the UI's functions, so nothing is inside what
 * changes. All of it or nothing: without the UI's four answers, every UI would start the picture over. */
static void mdv_install(void) {
    if (mdv_install_tried || !pslot_page) {
        return;
    }
    mdv_install_tried = 1;
    for (unsigned i = 0; i < MDV_UI; i++) {
        if (!mdv_ui_install(i)) {
            mdv_uninstall();
            mdv_why = mdv_ui[i].name;
            return;
        }
    }
    if (!pres_site_install(MDV_MAKE_SITE, MDV_MAKE, MDV_MAKE_STUB, (void *)mdv_make, mdv_site_patched)) {
        mdv_uninstall();
        mdv_why = "site";
        return;
    }
    mdv_site_installed = 1;
    if (!mdv_slot_swap((void *)mdv_fn.action, (void *)mdv_action)) {
        mdv_uninstall();
        mdv_why = "slot";
        return;
    }
    mdv_slot_installed = 1;
    /* the conversation's picture (header, talk): with Move pinned; without it the UI's, as before */
    if (mdv_conv_pinned &&
        pres_site_install(MDV_CONV_SITE, MDV_ADD, MDV_CONV_STUB, (void *)mdv_conv_add, mdv_conv_patched)) {
        mdv_conv_installed = 1;
    }
}
/* The session's end: X4's own way again; what runs is the UI's from here. */
static void mdv_restore(void) {
    if (!mdv_armed) {
        return;
    }
    if (!mdv_uninstall()) {
        mdv_why = "restore";
    }
    memset(mdv, 0, sizeof(mdv));
    mdv_made = NULL;
    mdv_armed = 0;
}
