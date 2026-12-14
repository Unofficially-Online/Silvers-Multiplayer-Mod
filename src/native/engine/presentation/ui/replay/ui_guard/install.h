/* UI guard, part: install, check, uninstall (the replay's pass), restore (the stop), and the arming. */

/* ---- Install, check, uninstall ---- */

/* X4's bytes back at every entry still ours; restored when no wanted entry is left patched. */
static void uiguard_uninstall(void) {
    for (unsigned i = uiguard_count; i-- > 0;) {
        if (!uiguard_on[i] || memcmp(X4B(pnat_base, uiguard_tab[i].rva), uiguard_patched[i], 5)) {
            continue;
        }
        if (pview_cas(uiguard_tab[i].rva, uiguard_patched[i], UIGUARD_BYTES(&uiguard_tab[i]), 5)) {
            uiguard_on[i] = 0;
        }
    }
    int clean = 1;
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (uiguard_on[i] || memcmp(X4B(pnat_base, uiguard_tab[i].rva), UIGUARD_BYTES(&uiguard_tab[i]), 5)) {
            if (uiguard_wanted(&uiguard_tab[i])) {
                clean = 0;
            }
        }
    }
    uiguard_restored = clean;
    uiguard_live = 0;
    if (clean) {
        uiguard_installed = 0;
    }
}
/* At the replay's first pass: the region written, then every wanted entry patched by compare-and-swap. */
static int uiguard_install(void) {
    if (uiguard_installed) {
        return 1;
    }
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (uiguard_wanted(&uiguard_tab[i]) &&
            memcmp(X4B(pnat_base, uiguard_tab[i].rva), UIGUARD_BYTES(&uiguard_tab[i]),
                   uiguard_tab[i].prefix)) {
            return 0;
        }
    }
    size_t size = uiguard_size_for(uiguard_count);
    if (!uiguard_region) {
        if (!(uiguard_region = uiguard_alloc(size))) {
            return 0;
        }
        uiguard_region_size = size;
    }
    DWORD old, ignored;
    if (!VirtualProtect(uiguard_region, uiguard_region_size, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(uiguard_region, 0xcc, uiguard_region_size);
    unsigned shared = uiguard_write_shared(uiguard_region);
    int ok = shared <= UIGUARD_SHARED;
    for (unsigned i = 0; ok && i < uiguard_count; i++) {
        ok = uiguard_write_entry(i, uiguard_stride(i));
    }
    if (!VirtualProtect(uiguard_region, uiguard_region_size, PAGE_EXECUTE_READ, &ignored) || !ok) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), uiguard_region, uiguard_region_size);
    if (!uiguard_unwind(shared)) {
        uiguard_stage = "unwind";
        return 0;
    }
    for (unsigned i = 0; i < uiguard_count; i++) {
        uiguard_tramp[i] = uiguard_stride(i);
        int32_t rel = (int32_t)((intptr_t)(uiguard_stride(i) + UIGUARD_STUB) -
                                (intptr_t)(X4B(pnat_base, uiguard_tab[i].rva) + 5));
        uiguard_patched[i][0] = 0xe9;
        memcpy(uiguard_patched[i] + 1, &rel, 4);
    }
    uiguard_restored = 0;
    uiguard_installed = 1;
    uiguard_live = 1;
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (!uiguard_wanted(&uiguard_tab[i])) {
            continue;
        }
        if (!pview_cas(uiguard_tab[i].rva, UIGUARD_BYTES(&uiguard_tab[i]), uiguard_patched[i], 5)) {
            uiguard_uninstall();
            uiguard_installed = 0;
            uiguard_live = 0;
            return 0;
        }
        uiguard_on[i] = 1;
    }
    return 1;
}
static int uiguard_intact(void) {
    if (!uiguard_installed || !uiguard_region) {
        return 0;
    }
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (uiguard_on[i] && memcmp(X4B(pnat_base, uiguard_tab[i].rva), uiguard_patched[i], 5)) {
            return 0;
        }
    }
    return 1;
}
static unsigned uiguard_installed_count(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < uiguard_count; i++) {
        n += uiguard_on[i];
    }
    return n;
}
static int uiguard_fail(const char *why) {
    uiguard_stage = "failed";
    if (!strcmp(uiguard_why_text, "-")) {
        uiguard_why_text = why;
    }
    return 0;
}
/* The replay's pass (uirep_pass) asks the guard after its own part.
 * 0 = stop: uirep_fail with uiguard_why_text. */
static int uiguard_pass(uint64_t tick) {
    if (!uiguard_armed) {
        return 1;
    }
    if (tick > pilot_stop) {
        uiguard_live = 0;
        if (uiguard_installed) {
            uiguard_uninstall();
            if (!uiguard_restored) {
                return uiguard_fail("ui_guard_restore");
            }
            uiguard_stage = "stopped";
        }
        return 1;
    }
    if (!uiguard_installed) {
        if (!uiguard_install()) {
            return uiguard_fail("ui_guard_install");
        }
        uiguard_stage = "live";
        return 1;
    }
    if (!uiguard_intact()) {
        return uiguard_fail("ui_guard_hook_lost");
    }
    return 1;
}
static void uiguard_restore(void) {
    if (!uiguard_armed) {
        return;
    }
    uiguard_live = 0;
    if (uiguard_installed) {
        uiguard_uninstall();
    }
    if (uiguard_installed) {
        uiguard_stage = "restore_refused";
    }
}

/* ---- Arming ---- */

/* Arming: Lua, after gate.ui_replay, before the first admitted tick.
 * An identical rerun after a reload answers 1. */
static int uiguard_refuse(const char *why) {
    uiguard_arm_why = why;
    return 0;
}
static int uiguard_arm_using(unsigned groups) {
    if (uiguard_armed) {
        return uiguard_groups == groups ? 1 : uiguard_refuse("rerun");
    }
    if (!groups || (groups & ~UIGUARD_ALL_GROUPS)) {
        return uiguard_refuse("groups");
    }
    if (!uirep_armed) {
        return uiguard_refuse("needs_ui_replay");
    }
    uiguard_groups = groups;
    uiguard_installed = 0;
    uiguard_restored = 1;
    uiguard_live = 0;
    uiguard_stage = "armed";
    uiguard_why_text = "-";
    uiguard_arm_why = "-";
    memset(uiguard_on, 0, sizeof(uiguard_on));
    memset((void *)uiguard_refused_by, 0, sizeof(uiguard_refused_by));
    uiguard_kinds();
    uiguard_passed = uiguard_queries = uiguard_refused = uiguard_ring_lost = uiguard_allowed = 0;
    uiguard_ring_head = uiguard_ring_tail = 0;
    uiguard_armed = 1;
    return 1;
}
static int uiguard_arm(unsigned groups) {
    if (uiguard_armed) {
        return uiguard_arm_using(groups);
    }
    if (stats.issued) {
        return uiguard_refuse("after_first_tick");
    }
    if (GetCurrentThreadId() != ui_thread) {
        return uiguard_refuse("thread");
    }
    if (!uiguard_pins()) {
        static char pin_why[32];
        snprintf(pin_why, sizeof(pin_why), "pins_ui_guard:%x", pin_failed_rva);
        return uiguard_refuse(pin_why);
    }
    return uiguard_arm_using(groups);
}
