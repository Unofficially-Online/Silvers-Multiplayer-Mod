/* path_release (core/gate/frame.h): the boot's menu passes counted by phase, every condition of an admitted
 * release (else the stop 22 after the release), a release without the join, and the join at the gate (the
 * completion token put back; 23 when the wait fails, 24 when the token was not alone). On the stand-in image
 * with every module disarmed; the MoveWorker seed (option 2) writes a thread's X4 block: not driven here. */
enum {
    TEST_GATE_RELEASE_MANAGER = 114237896, /* X4's pathing manager pointer (9.00 RVA) */
    TEST_GATE_RELEASE_DONE = 16,
    TEST_GATE_RELEASE_PASS = 24,
    TEST_GATE_RELEASE_STATE = 132,
    TEST_GATE_RELEASE_BUSY = 136,
};
static unsigned char *test_gate_release_manager(void) {
    static unsigned char manager[256];
    return manager;
}
/* The stand-in manager: idle (state 2, not busy) with this pass and done semaphore. */
static void test_gate_release_set(HANDLE pass, HANDLE done, int state, unsigned char busy) {
    unsigned char *manager = test_gate_release_manager();
    memcpy(manager + TEST_GATE_RELEASE_PASS, &pass, sizeof(pass));
    memcpy(manager + TEST_GATE_RELEASE_DONE, &done, sizeof(done));
    memcpy(manager + TEST_GATE_RELEASE_STATE, &state, sizeof(state));
    manager[TEST_GATE_RELEASE_BUSY] = busy;
}
/* The tokens a semaphore holds now (taken and put back). */
static LONG test_gate_release_tokens(HANDLE semaphore) {
    LONG n = 0;
    while (WaitForSingleObject(semaphore, 0) == WAIT_OBJECT_0) {
        ++n;
    }
    if (n) {
        assert(ReleaseSemaphore(semaphore, n, NULL));
    }
    return n;
}
/* A release that must stop with `reason` after releasing `released` tokens; the gate made active again. */
static void test_gate_release_stops(HANDLE pass, LONG count, LONG *previous, unsigned reason, LONG released) {
    LONG before = test_gate_release_tokens(pass);
    stats.reason = 0;
    assert(path_release(pass, count, previous));
    assert(stats.reason == reason && !stats.active && !path_pass_open);
    assert(test_gate_release_tokens(pass) == before + released);
    while (WaitForSingleObject(pass, 0) == WAIT_OBJECT_0) {
    }
    stats.active = 1;
    stats.restored = 0;
}
static void test_gate_release_boot(HANDLE pass) {
    __typeof__(path_boot_passes[0]) saved[3] = {path_boot_passes[0], path_boot_passes[1],
                                                path_boot_passes[2]};
    const int phases[4] = {0, 1, 2, -1}, counted[4] = {0, 1, 2, 0};
    boot_mode = 1;
    for (unsigned i = 0; i < 4; i++) {
        __typeof__(path_boot_passes[0]) before = path_boot_passes[counted[i]];
        boot_phase = phases[i];
        stats.reason = 0;
        assert(path_release(pass, 1, NULL));
        assert(path_boot_passes[counted[i]] == before + 1 && stats.reason == 0 && stats.active);
        assert(test_gate_release_tokens(pass) == 1 && WaitForSingleObject(pass, 0) == WAIT_OBJECT_0);
    }
    boot_mode = 0;
    boot_phase = 0;
    for (unsigned i = 0; i < 3; i++) {
        path_boot_passes[i] = saved[i];
    }
}
/* Not admitted: each condition alone; the release still happens, then the stop. */
static void test_gate_release_refused(HANDLE pass, HANDLE done, unsigned char *manager_at) {
    unsigned char *manager = test_gate_release_manager();
    LONG prior = 0;
    test_gate_release_set(pass, done, 2, 0);
    stats.active = 0;
    test_gate_release_stops(pass, 1, NULL, 22, 1);
    ui_thread = GetCurrentThreadId() + 1;
    test_gate_release_stops(pass, 1, NULL, 22, 1);
    ui_thread = GetCurrentThreadId();
    test_gate_release_stops(pass, 2, NULL, 22, 2);
    test_gate_release_stops(pass, 1, &prior, 22, 1);
    test_gate_release_stops(done, 1, NULL, 22, 1); /* not the manager's semaphore */
    while (WaitForSingleObject(done, 0) == WAIT_OBJECT_0) {
    }
    test_gate_release_set(pass, done, 1, 0);
    test_gate_release_stops(pass, 1, NULL, 22, 1);
    test_gate_release_set(pass, done, 2, 1);
    test_gate_release_stops(pass, 1, NULL, 22, 1);
    memset(manager_at, 0, 8); /* no manager yet */
    test_gate_release_stops(pass, 1, NULL, 22, 1);
    memcpy(manager_at, &manager, 8);
}
/* Admitted: without the join, then the join (put back, 24, 23); saved_joins: the count before. */
static void test_gate_release_joins(HANDLE pass, HANDLE done, __typeof__(path_joins) saved_joins) {
    /* Admitted without the join: released, the gate still active, no join counted. */
    test_gate_release_set(pass, done, 2, 0);
    stats.reason = 0;
    assert(path_release(pass, 1, NULL) && stats.active && stats.reason == 0 && path_joins == saved_joins);
    assert(test_gate_release_tokens(pass) == 1 && WaitForSingleObject(pass, 0) == WAIT_OBJECT_0);
    /* The join: the completion token taken and put back, the pass closed, one join counted. */
    path_options = 1;
    assert(ReleaseSemaphore(done, 1, NULL));
    assert(path_release(pass, 1, NULL) && stats.active && stats.reason == 0 && !path_pass_open);
    assert(path_joins == saved_joins + 1 && test_gate_release_tokens(done) == 1);
    assert(test_gate_release_tokens(pass) == 1 && WaitForSingleObject(pass, 0) == WAIT_OBJECT_0);
    /* Two completion tokens: one taken, the one put back was not alone: 24 (the pass stays open). */
    assert(ReleaseSemaphore(done, 1, NULL));
    assert(path_release(pass, 1, NULL) && !stats.active && stats.reason == 24 && path_pass_open);
    assert(path_joins == saved_joins + 1 && test_gate_release_tokens(done) == 2);
    path_pass_open = 0;
    stats.active = 1;
    stats.restored = 0;
    stats.reason = 0;
    while (WaitForSingleObject(done, 0) == WAIT_OBJECT_0) {
    }
    while (WaitForSingleObject(pass, 0) == WAIT_OBJECT_0) {
    }
    /* No done semaphore: the wait fails at once: 23. */
    test_gate_release_set(pass, NULL, 2, 0);
    assert(path_release(pass, 1, NULL) && !stats.active && stats.reason == 23 && path_pass_open);
    assert(path_joins == saved_joins + 1);
    assert(test_gate_release_tokens(pass) == 1);
    path_pass_open = 0;
}
static void test_gate_release(void) {
    const DWORD saved_ui = ui_thread;
    __typeof__(stats.active) saved_active = stats.active;
    __typeof__(stats.reason) saved_reason = stats.reason;
    __typeof__(stats.restored) saved_restored = stats.restored;
    __typeof__(boot_mode) saved_boot = boot_mode;
    __typeof__(boot_phase) saved_phase = boot_phase;
    __typeof__(path_options) saved_options = path_options;
    __typeof__(path_joins) saved_joins = path_joins;
    __typeof__(installed) saved_installed = installed;
    unsigned char *manager_at = image + x4_rva(TEST_GATE_RELEASE_MANAGER), saved_manager[8];
    unsigned char *manager = test_gate_release_manager();
    memcpy(saved_manager, manager_at, 8);
    memcpy(manager_at, &manager, 8);
    HANDLE pass = CreateSemaphoreW(NULL, 0, 8, NULL), done = CreateSemaphoreW(NULL, 0, 8, NULL);
    assert(pass && done);
    installed = 0;
    ui_thread = GetCurrentThreadId();
    stats.active = 1;
    stats.restored = 0;
    path_options = 0;
    boot_phase = 0;
    test_gate_release_boot(pass);
    test_gate_release_refused(pass, done, manager_at);
    test_gate_release_joins(pass, done, saved_joins);
    CloseHandle(pass);
    CloseHandle(done);
    memcpy(manager_at, saved_manager, 8);
    ui_thread = saved_ui;
    stats.active = saved_active;
    stats.reason = saved_reason;
    stats.restored = saved_restored;
    boot_mode = saved_boot;
    boot_phase = saved_phase;
    path_options = saved_options;
    path_joins = saved_joins;
    installed = saved_installed;
}
