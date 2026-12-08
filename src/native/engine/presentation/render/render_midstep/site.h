/* Render midstep, part: the site, X4's indirect call into our pointer slot; install, the tick check and
 * restore. */

/* ---- The site: X4's indirect call into our pointer slot ---- */

static int32_t rmid_disp_to(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(RMID_WAIT_SITE) + 6));
}
static int rmid_disp_fits(const void *target) {
    intptr_t d = (intptr_t)target - (intptr_t)(X4P(RMID_WAIT_SITE) + 6);
    return d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000;
}
/* 0 original (the import slot), 1 ours, -1 anything else. */
static int rmid_site_state(void) {
    unsigned char now[6];
    if (!read_local(X4P(RMID_WAIT_SITE), now, 6) || now[0] != 0xff || now[1] != 0x15) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 2, 4);
    if (d == rmid_disp_to(X4P(RMID_WAIT_IAT))) {
        return 0;
    }
    if (rmid_page && d == rmid_disp_to(rmid_page)) {
        return 1;
    }
    return -1;
}
/* One 16-byte CAS of the aligned block that holds the displacement. */
static int rmid_site_swap(int32_t expected, int32_t value) {
    unsigned char *block = X4P(((RMID_WAIT_SITE + 2) & ~15u));
    const unsigned at = (RMID_WAIT_SITE + 2) & 15u;
    DWORD old, ignored;
    if (at + 4 > 16 || !VirtualProtect(block, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 current, desired;
    memcpy(&current, (const void *)block, 16);
    desired = current;
    int ok = !memcmp((unsigned char *)&current + at, &expected, 4);
    if (ok) {
        memcpy((unsigned char *)&desired + at, &value, 4);
        ok = __sync_val_compare_and_swap((unsigned __int128 *)block, current, desired) == current;
    }
    VirtualProtect(block, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), block, 16);
    return ok;
}
static DWORD WINAPI rmid_wait(HANDLE handle, DWORD ms);
static unsigned char *rmid_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(RMID_WAIT_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 4096,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (rmid_disp_fits(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* Main thread, gate tick, before the first midstep: pins, events, the page, the site. */
static int rmid_install(void) {
    if (rmid_installed) {
        return 1;
    }
    if (rmid_failed) {
        return 0;
    }
    if (GetCurrentThreadId() != main_thread) {
        return 0;
    }
    if (!rmid_pins()) {
        return rmid_fail(strcmp(rmid_why, "-") ? rmid_why : "pins");
    }
    if (rmid_site_state() != 0) {
        return rmid_fail("site");
    }
    if (!rmid_ready_event && !(rmid_ready_event = CreateEventW(NULL, FALSE, FALSE, NULL))) {
        return rmid_fail("event");
    }
    if (!rmid_flipped_event && !(rmid_flipped_event = CreateEventW(NULL, FALSE, FALSE, NULL))) {
        return rmid_fail("event");
    }
    if (!rmid_timer) { /* a high-resolution waitable timer, else an ordinary one, else millisecond waits */
        rmid_timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002u, TIMER_ALL_ACCESS);
        if (!rmid_timer) {
            rmid_timer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS);
        }
    }
    if (!rmid_page && !(rmid_page = rmid_alloc_page())) {
        return rmid_fail("page");
    }
    if (!rmid_fn.flush) {
        rmid_resolve();
    }
    void *target = (void *)rmid_wait;
    DWORD old, ignored;
    if (!VirtualProtect(rmid_page, 4096, PAGE_READWRITE, &old)) {
        return rmid_fail("page");
    }
    memcpy(rmid_page, &target, 8);
    if (!VirtualProtect(rmid_page, 4096, PAGE_READONLY, &ignored)) {
        return rmid_fail("page");
    }
    InterlockedExchange(&rmid_state, RMID_IDLE);
    InterlockedExchange(&rmid_active, 1);
    if (!rmid_site_swap(rmid_disp_to(X4P(RMID_WAIT_IAT)), rmid_disp_to(rmid_page))) {
        InterlockedExchange(&rmid_active, 0);
        return rmid_fail("site_swap");
    }
    rmid_installed = 1;
    rmid_restored = 0;
    rmid_stage = "installed";
    return 1;
}
/* Main-thread gate tick: the site still ours, no failure. */
static int rmid_check(void) {
    if (!rmid_installed) {
        return !InterlockedCompareExchange(&rmid_failures, 0, 0);
    }
    if (InterlockedCompareExchange(&rmid_failures, 0, 0)) {
        return 0;
    }
    if (rmid_site_state() != 1) {
        return rmid_fail("site_changed");
    }
    return 1;
}
/* Main-thread gate tick: installed once the render-only frames are ready, then checked. */
static int rmid_tick_check(void) {
    if (!rmid_armed) {
        return 1;
    }
    if (!rmid_installed && !rmid_failed && InterlockedCompareExchange(&rf_ready_flag, 0, 0) &&
        !rmid_install()) {
        return 0;
    }
    return rmid_check();
}
/* finish(): new midsteps end; the site back by CAS (a foreign value stays). A wait in progress finishes its
 * duty. */
static void rmid_restore(void) {
    InterlockedExchange(&rmid_active, 0);
    rmid_deferred = 0;
    if (!rmid_installed) {
        return;
    }
    if (rmid_site_state() == 1 && rmid_site_swap(rmid_disp_to(rmid_page), rmid_disp_to(X4P(RMID_WAIT_IAT)))) {
        rmid_installed = 0;
        rmid_restored = 1;
    }
    if (rmid_armed && strcmp(rmid_stage, "failed")) {
        rmid_stage = "stopped";
    }
}
