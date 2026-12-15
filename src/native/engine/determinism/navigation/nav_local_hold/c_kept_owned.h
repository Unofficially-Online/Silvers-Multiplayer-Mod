/* Nav local hold, C build only (Rust since part 2): ownership (the preview hold's entry too), the tick check
 * and the restore. */

/* ---- Ownership, check, restore ---- */

static int nrw_owned(void) {
    return nlh_step_owned() && (!nrw_installed || (nrw_state() == 1 && nrw_page_ok()));
}
/* Every gate tick: 0 (stop 198) when the entry or our page changed. */
static int nrw_check(void) {
    if (InterlockedCompareExchange64(&nrw_failures, 0, 0)) {
        return 0;
    }
    if (!nrw_owned()) {
        nrw_stage = "site_changed";
        InterlockedIncrement64(&nrw_failures);
        return 0;
    }
    return 1;
}
/* At the stop: the hold and the store owner end, X4's bytes back. */
static void nrw_restore(void) {
    InterlockedExchange(&nlh_on, 0); /* the hold ends with the gate: every call runs as X4's own from here */
    if (!nrw_installed) {
        return;
    }
    if (nrw_state() != 1) {
        nrw_stage = "restore_foreign";
        return;
    }
    if (nrw_switch(0)) {
        nrw_installed = 0;
        nrw_restored = 1;
        nrw_stage = "restored";
        if (nlh_stage[0] == 'a') {
            nlh_stage = "restored";
        }
    } else {
        nrw_stage = "restore_busy";
    }
}
