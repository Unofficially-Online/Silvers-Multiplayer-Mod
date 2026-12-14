/* gate.c part 4, the gate's small answers for other modules: the pathing pass's thread classes and their
 * names, the boot's bound, the hot joiner's catch-up, replayed IDs and package lines, the step rate's scaling
 * of the midstep periods and the load of one more drawn frame. Each case puts back what it set. */
static void test_gate_answer_threads(void) {
    const DWORD saved_ui = ui_thread, saved_main = main_thread, self = GetCurrentThreadId();
    const LONG saved_open = InterlockedExchange(&path_pass_open, 0);
    ui_thread = self;
    main_thread = self + 4;
    assert(path_thread_class() == PATH_THREAD_MOVEWORKER);
    ui_thread = self + 8;
    main_thread = self;
    assert(path_thread_class() == PATH_THREAD_MAIN);
    main_thread = self + 4;
    assert(path_thread_class() == PATH_THREAD_OTHER);
    InterlockedExchange(&path_pass_open, 1);
    assert(path_thread_class() == PATH_THREAD_PASS);
    InterlockedExchange(&path_pass_open, saved_open);
    ui_thread = saved_ui;
    main_thread = saved_main;
    assert(!strcmp(path_thread_name(PATH_THREAD_NONE), "none"));
    assert(!strcmp(path_thread_name(PATH_THREAD_MOVEWORKER), "moveworker"));
    assert(!strcmp(path_thread_name(PATH_THREAD_OTHER), "other"));
    assert(!strcmp(path_thread_name(PATH_THREAD_OTHER + 1), "?"));
    const unsigned saved_enabled = portable_wire_enabled, saved_startup = portable_wire_startup_ms;
    portable_wire_enabled = 0;
    portable_wire_startup_ms = 1234;
    assert(boot_limit_ms() == BOOT_LIMIT_MS);
    portable_wire_enabled = 1;
    assert(boot_limit_ms() == 1234);
    portable_wire_enabled = saved_enabled;
    portable_wire_startup_ms = saved_startup;
}
static void test_gate_answer_join(void) {
    static char lua[] = "a=1\nnamex=2\nname=value\nname=late";
    char out[8];
    const int saved_based = join_rx.based;
    const uint64_t saved_handover = join_rx.handover, saved_issued = stats.issued;
    const uint64_t saved_got = join_ids_replay_got[3];
    char *const saved_lua = join_rx.t.lua;
    const size_t saved_len = join_rx.t.lua_len;
    join_rx.based = 0;
    assert(!join_catching_up());
    join_rx.based = 1;
    join_rx.handover = UINT64_MAX;
    assert(join_catching_up()); /* no handover yet */
    stats.issued = 10;
    join_rx.handover = 11;
    assert(join_catching_up());
    join_rx.handover = 10;
    assert(!join_catching_up());
    join_ids_replay_got[3] = 77;
    assert(pjoin_replay_got(3) == 77 && !pjoin_replay_got(JOIN_IDS_REPLAY_MAX));
    join_rx.t.lua = lua;
    join_rx.t.lua_len = sizeof(lua) - 1;
    assert(join_package_line("name", out, sizeof(out)) && !strcmp(out, "value")); /* not namex, the first */
    assert(join_package_line("a", out, sizeof(out)) && !strcmp(out, "1"));
    assert(!join_package_line("name", out, 5)); /* "value" and its 0 need 6 */
    assert(join_package_line("name", out, 6) && !strcmp(out, "value"));
    assert(!join_package_line("nam", out, sizeof(out)) && !join_package_line("b", out, sizeof(out)));
    join_rx.t.lua_len = 3; /* "a=1" only: nothing past the length is read */
    assert(!join_package_line("name", out, sizeof(out)) && join_package_line("a", out, sizeof(out)));
    join_rx.based = 0;
    assert(!join_package_line("a", out, sizeof(out)));
    join_rx.based = saved_based;
    join_rx.handover = saved_handover;
    join_rx.t.lua = saved_lua;
    join_rx.t.lua_len = saved_len;
    join_ids_replay_got[3] = saved_got;
    stats.issued = saved_issued;
}
static void test_gate_answer_rates(void) {
    const LONG64 saved_period = rmid_period, saved_unit = rmid_unit, saved_gap = rmid_unit_gap;
    const LONG64 saved_cur = rmid_period_cur;
    int64_t saved_ph[RMID_PHASES], saved_unit_ph[RMID_PHASES];
    memcpy(saved_ph, rmid_period_ph, sizeof(saved_ph));
    memcpy(saved_unit_ph, rmid_unit_ph, sizeof(saved_unit_ph));
    rmid_period = 1000;
    rmid_unit = 0;
    rmid_unit_gap = -5;
    rmid_period_cur = 300;
    for (unsigned i = 0; i < RMID_PHASES; i++) {
        rmid_period_ph[i] = 600 + i;
        rmid_unit_ph[i] = -9;
    }
    gate_rate_switched(0, 60);
    assert(rmid_period == 1000 && rmid_period_cur == 300 && rmid_period_ph[0] == 600);
    gate_rate_switched(30, 60); /* the periods halve; a period of 0 or less stays */
    assert(rmid_period == 500 && rmid_unit == 0 && rmid_unit_gap == -5 && rmid_period_cur == 150);
    assert(rmid_period_ph[1] == 300 && rmid_period_ph[3] == 301 && rmid_unit_ph[2] == -4);
    gate_rate_switched(60, 30); /* the prediction models back */
    rmid_period = saved_period;
    rmid_unit = saved_unit;
    rmid_unit_gap = saved_gap;
    rmid_period_cur = saved_cur;
    memcpy(rmid_period_ph, saved_ph, sizeof(saved_ph));
    memcpy(rmid_unit_ph, saved_unit_ph, sizeof(saved_unit_ph));
    const unsigned saved_fps = rf_fps;
    const int saved_park = park_armed;
    const LONG saved_ready = rf_ready_flag;
    const uint64_t saved_frames = rf_frames;
    const int64_t saved_estimate = rf_estimate, saved_mid = rmid_estimate;
    rf_fps = 0;
    park_armed = 0;
    rf_ready_flag = 1;
    assert(!gate_rate_frame_us());
    rf_fps = 60;
    park_armed = 1;
    assert(!gate_rate_frame_us());
    park_armed = 0;
    rf_ready_flag = 0;
    assert(!gate_rate_frame_us());
    rf_ready_flag = 1;
    rf_frames = 0;
    rf_estimate = 25000000;
    rmid_estimate = 0;
    assert(gate_rate_frame_us() == RMID_COST_US); /* nothing measured */
    rmid_estimate = 20000000;
    assert(rf_us(20000000) && gate_rate_frame_us() == rf_us(20000000)); /* no render-only frame drawn */
    rf_frames = 1;
    assert(gate_rate_frame_us() == rf_us(25000000) + RF_MARGIN_US);
    rf_estimate = 1000;
    assert(gate_rate_frame_us() == rf_us(20000000)); /* the larger of the two */
    rf_fps = saved_fps;
    park_armed = saved_park;
    rf_ready_flag = saved_ready;
    rf_frames = saved_frames;
    rf_estimate = saved_estimate;
    rmid_estimate = saved_mid;
}
static void test_gate_answers(void) {
    test_gate_answer_threads();
    test_gate_answer_join();
    test_gate_answer_rates();
    printf("x4 gate answers: thread classes, boot bound, join lines, rate scaling, frame load PASS\n");
}
