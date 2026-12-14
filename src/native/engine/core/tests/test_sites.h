/* accept_ui (core/gate/sites.h): the UI thread is accepted; any other thread is refused outside the boot, and
 * in the boot while no step was issued and on the main thread (before any read of X4's thread block). */
static void test_sites(void) {
    const DWORD saved_ui = ui_thread, saved_main = main_thread;
    const int saved_mode = boot_mode, saved_phase = boot_phase, saved_adopted = boot_adopted;
    const uint64_t saved_issued = stats.issued;
    const DWORD self = GetCurrentThreadId();
    ui_thread = self;
    assert(accept_ui());
    ui_thread = self + 4;
    boot_mode = 0;
    assert(!accept_ui());
    boot_mode = 1;
    boot_phase = 3;
    boot_adopted = 0;
    stats.issued = 0;
    main_thread = self + 8;
    assert(!accept_ui() && ui_thread == self + 4 && !boot_adopted);
    stats.issued = 1;
    main_thread = self;
    assert(!accept_ui() && ui_thread == self + 4 && !boot_adopted);
    ui_thread = saved_ui;
    main_thread = saved_main;
    boot_mode = saved_mode;
    boot_phase = saved_phase;
    boot_adopted = saved_adopted;
    stats.issued = saved_issued;
    printf("x4 sites: accept_ui takes the UI thread, refuses the others and the boot's main thread PASS\n");
}
