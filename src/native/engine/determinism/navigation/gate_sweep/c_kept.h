/* Gate sweep, kept C part (both builds; RESHAPE CORE-REQUESTS "gate_sweep"): the two vtable entries' swaps,
 * install, uninstall and the tick check. */

static int gsw_swap(unsigned slot, void *expected, void *value) {
    void *volatile *at = (void *volatile *)(void *)(X4P(GSW_GATE_VT) + slot * 8u);
    DWORD old, ignored;
    if (!VirtualProtect((void *)at, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer(at, value, expected);
    VirtualProtect((void *)at, 8, old, &ignored);
    return actual == expected;
}
static void gsw_uninstall(void) {
    if (!gsw_installed) {
        return;
    }
    gsw_installed = 0;
    if (!gsw_swap(GSW_UPDATE_SLOT, (void *)gsw_update, (void *)X4P(GSW_UPDATE))) {
        gsw_why = "restore";
    }
    if (!gsw_swap(GSW_TRIGGER_SLOT, (void *)gsw_trigger, (void *)X4P(GSW_TRIGGER))) {
        gsw_why = "restore";
    }
}
static int gsw_install(void) {
    if (gsw_installed) {
        return 1;
    }
    memset(gsw_entries, 0, sizeof(gsw_entries));
    gsw_installed = 1;
    if (!gsw_swap(GSW_TRIGGER_SLOT, (void *)X4P(GSW_TRIGGER), (void *)gsw_trigger)) {
        gsw_installed = 0;
        gsw_why = "entry";
        return 0;
    }
    if (!gsw_swap(GSW_UPDATE_SLOT, (void *)X4P(GSW_UPDATE), (void *)gsw_update)) {
        gsw_swap(GSW_TRIGGER_SLOT, (void *)gsw_trigger, (void *)X4P(GSW_TRIGGER));
        gsw_installed = 0;
        gsw_why = "entry";
        return 0;
    }
    return 1;
}
/* The tick check (core/gate.c, stop 229). */
static int gsw_check(void) {
    if (!gsw_installed) {
        return 1;
    }
    void *const *vt = (void *const *)(void *)X4P(GSW_GATE_VT);
    if (vt[GSW_UPDATE_SLOT] == (void *)gsw_update && vt[GSW_TRIGGER_SLOT] == (void *)gsw_trigger) {
        return 1;
    }
    if (!strcmp(gsw_check_why, "-")) {
        gsw_check_why = "entry_lost";
    }
    return 0;
}
