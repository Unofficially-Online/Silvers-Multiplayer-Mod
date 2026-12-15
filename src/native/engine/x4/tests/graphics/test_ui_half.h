/* native_gate_ui_half (lockstep_ui_half.h): the skip rule (the burst window, the interval,
 * the clock going back), the per-object slots (each scene / manager on its own clock; a full
 * table runs everything), the conditions (off, another thread, no fullscreen menu), a manager
 * whose engine list holds a Lua engine or cannot be read; with X4.exe the pinned call site,
 * the scene update, UpdateScriptEngines and its vtable slot. No X4 code runs. */
static unsigned test_uhf_menu;
static unsigned char test_uhf_menu_fn(void) {
    return (unsigned char)test_uhf_menu;
}
static void test_uhf_managers(void) {
    /* A manager's list: a Lua engine, an unreadable list or too many engines mean 'has Lua' (it
     * always runs). */
    static void *engine_vt[2], *engines[3][1], *list[3];
    static unsigned char manager[0x40];
    engines[0][0] = (void *)&engine_vt[0];
    engines[1][0] = (void *)(X4P(UHF_LUA_VT));
    engines[2][0] = (void *)&engine_vt[1];
    list[0] = engines[0];
    list[1] = engines[2];
    list[2] = engines[1];
    void **p = list;
    uint64_t count = 2;
    memcpy(manager + UHF_LIST, &p, 8);
    memcpy(manager + UHF_COUNT, &count, 8);
    assert(!uhf_has_lua(manager));
    count = 3;
    memcpy(manager + UHF_COUNT, &count, 8);
    assert(uhf_has_lua(manager));
    count = UHF_LIST_MAX + 1;
    memcpy(manager + UHF_COUNT, &count, 8);
    assert(uhf_has_lua(manager));
    p = NULL;
    count = 1;
    memcpy(manager + UHF_LIST, &p, 8);
    memcpy(manager + UHF_COUNT, &count, 8);
    assert(uhf_has_lua(manager));
}
static void test_ui_half(void) {
    /* The rule: the burst window runs, then skips until the interval, then runs; nothing before a
     * first update. */
    assert(!uhf_skip_due(5000, 0, 50000));
    assert(!uhf_skip_due(10000, 10000, 50000) && !uhf_skip_due(10000 + UHF_BURST_US - 1, 10000, 50000));
    assert(uhf_skip_due(10000 + UHF_BURST_US, 10000, 50000) && uhf_skip_due(10000 + 49999, 10000, 50000));
    assert(!uhf_skip_due(10000 + 50000, 10000, 50000) && !uhf_skip_due(9000, 10000, 50000) &&
           !uhf_skip_due(20000, 10000, 0));
    /* The slots: one per object, a full table answers NULL. */
    memset(uhf.last, 0, sizeof(uhf.last));
    static unsigned char objects[UHF_OBJECTS + 1];
    for (unsigned i = 0; i < UHF_OBJECTS; i++) {
        assert(uhf_slot(objects + i) != NULL);
    }
    assert(uhf_slot(objects) == uhf_slot(objects) && uhf_slot(objects + UHF_OBJECTS) == NULL);
    memset(uhf.last, 0, sizeof(uhf.last));
    /* The conditions: off, another thread, no menu: no skip and nothing counted as a run. */
    const DWORD saved_thread = ui_thread;
    const unsigned saved_hz = uhf.hz;
    const uint64_t saved_interval = uhf.interval_us;
    const uhf_menu_fn saved_menu = uhf.menu_shown;
    uint64_t *slot = NULL;
    uhf.hz = 0;
    assert(!uhf_skip(objects, &slot) && !slot);
    uhf.hz = 20;
    uhf.interval_us = 50000;
    uhf.menu_shown = test_uhf_menu_fn;
    ui_thread = GetCurrentThreadId() + 1;
    const uint64_t foreign = uhf.foreign;
    assert(!uhf_skip(objects, &slot) && !slot && uhf.foreign == foreign + 1);
    ui_thread = GetCurrentThreadId();
    test_uhf_menu = 0;
    const uint64_t no_menu = uhf.no_menu;
    assert(!uhf_skip(objects, &slot) && !slot && uhf.no_menu == no_menu + 1);
    /* A menu: the first call runs (no last update), a call just after the burst window is
     * skipped, one past the interval runs. */
    test_uhf_menu = 1;
    assert(!uhf_skip(objects, &slot) && slot);
    *slot = uhf_now_us() - 2 * UHF_BURST_US;
    assert(uhf_skip(objects, &slot) && slot);
    *slot = uhf_now_us() - 60000;
    assert(!uhf_skip(objects, &slot));
    /* Another object keeps its own clock. */
    uint64_t *other = NULL;
    assert(!uhf_skip(objects + 1, &other) && other && other != slot);
    test_uhf_managers();
    /* The status row. */
    char out[384];
    assert(uhf_status(out, sizeof(out)) > 0 && strstr(out, "hz=20 ") && strstr(out, " stage="));
    ui_thread = saved_thread;
    uhf.hz = saved_hz;
    uhf.interval_us = saved_interval;
    uhf.menu_shown = saved_menu;
    memset(uhf.last, 0, sizeof(uhf.last));
    printf("ui half verified (the skip rule, per-object clocks, off / foreign / no menu, "
           "Lua engine lists, the status)\n");
}
static void test_ui_half_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    assert(uhf_call_state() == 0 && uhf_slot_state() == 0 && uhf_pins_ok());
    /* The call is guarded by the root's bit 0x2000 and takes the time from +0x4e0; nothing reads
     * rax after it. */
    static const unsigned char guard[] = {0xb8, 0x00, 0x20, 0x00, 0x00, 0x66, 0x85, 0x42, 0x2c, 0x74,
                                          0x0c, 0x44, 0x8b, 0x87, 0xe0, 0x04, 0x00, 0x00, 0xe8};
    assert(!memcmp(X4P(UHF_SITE - 18u), guard, sizeof(guard)) && X4P(UHF_SITE + 5u)[0] == 0x48 &&
           X4P(UHF_SITE + 6u)[0] == 0x8b);
    /* UpdateScriptEngines: the list at +0x28, its count at +0x38, each engine's vfunc5 (+0x28). */
    static const unsigned char list[] = {0x48, 0x8b, 0x79, 0x28}, count[] = {0x48, 0x8b, 0x41, 0x38},
                               call5[] = {0xff, 0x50, 0x28};
    assert(!memcmp(X4P(UHF_ENGINES + 0xau), list, 4) && !memcmp(X4P(UHF_ENGINES + 0x11u), count, 4) &&
           !memcmp(X4P(UHF_ENGINES + 0x36u), call5, 3));
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("pinned native image ui half verified (the scene update's call and guard, "
           "UpdateScriptEngines, its vtable slot)\n");
}
