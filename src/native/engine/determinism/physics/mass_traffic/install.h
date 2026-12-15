/* Mass traffic, part: arming (the shared patches once, for whichever pass is armed first), the tick check,
 * restore. */

/* The shared patches, once, for whichever pass is armed first. */
static int mt_install(void) {
    if (mt_installed) {
        return 1;
    }
    if (!mt_pins_ok()) {
        mt_stage = "pins";
        return 0;
    }
    for (unsigned i = 0; i < MT_SITES; i++) {
        if (mt_site_state(i) != 0) {
            mt_stage = "site";
            return 0;
        }
    }
    if (!mt_page) {
        mt_page = mt_page_near();
    }
    if (!mt_page) {
        mt_stage = "page";
        return 0;
    }
    void *entries[MT_SITES] = {(void *)mt_try_enter, (void *)mt_wait};
    memcpy(mt_page, entries, sizeof(entries));
    mt_frame = UINT64_MAX;
    mt_first_skip = 0;
    mt_restored = 0;
    mt_failures = 0;
    mt_nowait_prepare(); /* X4MP_TRAFFIC_NOWAIT, once with the shared patches */
    mt_try_total = mt_try_failed = mt_frame_try = mt_frame_failed = 0;
    if (!mt_install_patches()) {
        mt_remove_patches();
        mt_stage = "cas";
        return 0;
    }
    mt_quit_install();
    mt_pose_install();
    InterlockedExchange(&mt_active, 1);
    mt_patched = 1;
    mt_installed = 1;
    mt_stage = "armed";
    return 1;
}
static int mt_arm_pass(mt_pass *p, int mode) {
    if (p->mode != MT_OFF) {
        return stats.active && mode == p->mode; /* Identical rerun after a loading-UI reload. */
    }
    if ((mode != MT_SYNC && mode != MT_OBSERVE) || !stats.active || !boot_mode || boot_phase ||
        stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!mt_install()) {
        return 0;
    }
    unsigned char *slot = p->slot;
    mt_pass_reset(p);
    p->slot = slot;
    p->mode = mode;
    return 1;
}
static int mt_arm(int mode) {
    return mt_arm_pass(&mt_traffic, mode);
}
static int mt_region_arm(int mode) {
    return mt_arm_pass(&mt_region, mode);
}
static int mt_owned(void) {
    if (!mt_patched) {
        return 1;
    }
    for (unsigned i = 0; i < MT_SITES; i++) {
        if (mt_site_state(i) != 1) {
            return 0;
        }
    }
    void *entries[MT_SITES];
    memcpy(entries, mt_page, sizeof(entries));
    return entries[0] == (void *)mt_try_enter && entries[1] == (void *)mt_wait;
}
/* Main-thread tick check; any failure stops the gate with reason 100. */
static int mt_check(void) {
    if (InterlockedCompareExchange64(&mt_failures, 0, 0)) {
        return 0;
    }
    const char *why = !mt_owned()                            ? "site_changed"
                      : mt_pose_done && mt_pose_state() != 1 ? "pose_site_changed"
                      : !mt_pins_ok()                        ? "block_changed"
                                                             : NULL;
    if (why) {
        return mt_fail(why);
    }
    return 1;
}
static void mt_restore(void) {
    mt_late_finish(1); /* a nowait pass still pending: collected before the bytes go back */
    InterlockedExchange(&mt_active, 0);
    mt_unhold(&mt_traffic);
    mt_unhold(&mt_region);
    mt_quit_remove();
    mt_pose_remove();
    if (!mt_installed) {
        return;
    }
    if (mt_patched) {
        if (!mt_remove_patches()) {
            return;
        }
        mt_patched = 0;
    }
    mt_restored = 1;
    mt_installed = 0;
}
