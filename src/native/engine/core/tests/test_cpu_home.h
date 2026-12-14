/* core/cpu_home.h: the choice of the cores, then this PC's own answer, set and put back. */
static void test_cpu_home(void) {
    uint32_t next = 0;
    const chome_cache x3d[2] = {{0xffffu, 96u << 20}, {0xffff0000u, 32u << 20}},
                      turned[2] = {{0xffffu, 32u << 20}, {0xffff0000u, 96u << 20}},
                      equal[2] = {{0xffffu, 32u << 20}, {0xffff0000u, 32u << 20}},
                      close[2] = {{0xffffu, 40u << 20}, {0xffff0000u, 32u << 20}};
    assert(chome_pick(x3d, 2, 0, &next) == 0 && next == 32u << 20);
    assert(chome_pick(turned, 2, 0, &next) == 1);
    assert(chome_pick(equal, 2, 0, &next) == -1 && chome_pick(equal, 2, 1, &next) == 0);
    assert(chome_pick(close, 2, 0, &next) == -1);
    assert(chome_pick(x3d, 1, 0, &next) == -1 && chome_pick(x3d, 1, 1, &next) == -1);
    assert(chome_role(1, 0, 30) == 0 && chome_role(2, 30, 30) == 0 && chome_role(2, 30, 10) == 1 &&
           chome_role(3, 20, 20) == 0 && chome_role(3, 20, 10) == -1);
    { /* the large cache's owner: the lowest process ID at first; then whoever has been slower for 10 s, not within 30 s of a change */
        const LONG pids[2] = {30, 10}, same[2] = {26000, 23000}, slow[2] = {28000, 22000},
                   none[2] = {28000, 0};
        unsigned looks = 0;
        assert(chome_owner(pids, slow, 2, 0, 30, 0, &looks) == 10 &&
               chome_owner(pids, slow, 2, 99, 10, 0, &looks) == 10 &&
               chome_owner(pids, slow, 1, 30, 30, 0, &looks) == 30);
        for (unsigned k = 0; k < 9; k++) {
            assert(chome_owner(pids, same, 2, 10, 30, 60000, &looks) == 10 &&
                   !looks); /* 13 % is not enough */
        }
        for (unsigned k = 0; k < 9; k++) {
            assert(chome_owner(pids, none, 2, 10, 30, 60000, &looks) == 10 &&
                   !looks); /* its owner's step isn't known yet */
        }
        for (unsigned k = 0; k < 4; k++) {
            assert(chome_owner(pids, slow, 2, 10, 30, 60000, &looks) == 10 && looks == k + 1);
        }
        assert(chome_owner(pids, same, 2, 10, 30, 60000, &looks) == 10 && !looks); /* not in a row */
        for (unsigned k = 0; k < 4; k++) {
            assert(chome_owner(pids, slow, 2, 10, 30, 60000, &looks) == 10);
        }
        assert(chome_owner(pids, slow, 2, 10, 30, 29999, &looks) == 10 &&
               chome_owner(pids, slow, 2, 10, 30, 30000, &looks) == 30 && !looks);
        for (unsigned k = 0; k < 9; k++) {
            assert(chome_owner(pids, slow, 2, 30, 10, 60000, &looks) ==
                   30); /* the quicker one never takes it */
        }
    }
    /* the simulation thread's core: the fastest inside the base, never processor 0's, another one for each X4 */
    chome_core c[12];
    for (unsigned i = 0; i < 12; i++) {
        c[i].mask = 3ull << (2 * i);
        c[i].speed = i < 8 ? 1u : 0u;
    }
    assert(chome_core_pick(c, 12, 0xffffffu, 0) == c[3].mask &&
           chome_core_pick(c, 12, 0xffffffu, 1) == c[4].mask &&
           chome_core_pick(c, 12, 0xffffffu, 7) == c[3].mask);
    assert(chome_core_pick(c, 12, 0xff0000u, 0) == c[10].mask && chome_core_pick(c, 12, 0xfc0000u, 0) == 0 &&
           chome_core_pick(c, 3, 0xffffffu, 0) == 0);
    char line[256];
    const DWORD saved_ui = ui_thread;
    ui_thread = GetCurrentThreadId();
    const int armed = chome_arm(2, 1);
    assert(chome_status(line, sizeof(line)));
    assert(armed == chome_armed && armed == (chome_role_now != -2));
    typedef BOOL(WINAPI * get_fn)(HANDLE, ULONG *, ULONG, ULONG *);
    const get_fn get =
            (get_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetProcessDefaultCpuSets");
    const get_fn get_thread =
            (get_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadSelectedCpuSets");
    ULONG ids[64], want[64], count = 0;
    if (armed && get && get_thread) {
        const uint64_t rest = chome_base_now & ~chome_core_now;
        assert(get(GetCurrentProcess(), ids, 64, &count) &&
               count == (rest == chome_all ? 0 : chome_ids(rest, want)));
        assert(get_thread(GetCurrentThread(), ids, 64, &count) &&
               count == (chome_core_now ? chome_ids(chome_base_now, want) : 0));
        chome_polled = 0;
        chome_tick();
        assert(chome_armed);
    }
    chome_restore();
    assert(!chome_armed && (!get || (get(GetCurrentProcess(), ids, 64, &count) && count == 0)) &&
           (!get_thread || (get_thread(GetCurrentThread(), ids, 64, &count) && count == 0)));
    ui_thread = saved_ui;
    printf("cpu home: this PC %s PASS\n", line);
}
