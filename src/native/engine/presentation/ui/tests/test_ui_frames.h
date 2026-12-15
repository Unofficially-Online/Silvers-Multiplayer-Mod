/* native_gate_ui_frames (presentation/ui/ui_frames.h): the configuration, the holomap's step brought to the frame's display time
 * over whole steps, an extra frame's pass on fake engine memory (the map cameras found, each holomap moved once to the
 * frame's time in the view scope, its bank refilled into the read bank, slot 6 run with the extra-frame flag, the thread's
 * word on the render stream), what it never does (step frames, 'observe', no menu, a joiner catching up), a fault in the
 * holomap, the measurement (the map picture per frame kind, its age) and the probe-facing flag; with X4.exe the pinned
 * functions and the layout the module relies on. No X4 code runs. */
static unsigned test_uif_menu = 1, test_uif_moves, test_uif_refills, test_uif_ui_calls, test_uif_fault;
static unsigned char *test_uif_moved[4], *test_uif_refilled[4], *test_uif_blocks[4];
static double test_uif_last_seen, test_uif_real_seen;
static LONG test_uif_extra_in_move, test_uif_extra_in_ui;
static DWORD test_uif_scope_in_move;
static unsigned test_uif_view_scope;
static volatile uint64_t *test_uif_word;
static unsigned char test_uif_menu_fn(void) {
    return (unsigned char)test_uif_menu;
}
/* X4's HoloMap Move as far as the module relies on it: its step from X4's real time against +0x2c8, then +0x2c8 = real. */
static void test_uif_holomap_move(void *self) {
    unsigned char *h = self;
    if (test_uif_fault) {
        volatile int *bad = NULL;
        *bad = 1;
    }
    double real = 0, last = 0;
    memcpy(&real, image + REAL_RVA, 8);
    memcpy(&last, h + UIF_LAST, 8);
    test_uif_last_seen = last;
    test_uif_real_seen = real;
    test_uif_extra_in_move = InterlockedCompareExchange(&uif_extra, 0, 0);
    test_uif_scope_in_move = rid_scope_thread;
    test_uif_view_scope = view_ui_scope();
    if (test_uif_moves < 4) {
        test_uif_moved[test_uif_moves] = h;
    }
    ++test_uif_moves;
    memcpy(h + UIF_LAST, &real, 8);
    if (test_uif_word) {
        *test_uif_word = render_rng_step(*test_uif_word); /* a draw: the render stream's */
    }
}
static uint64_t test_uif_refill(void *camera, void *block) {
    if (test_uif_refills < 4) {
        test_uif_refilled[test_uif_refills] = camera;
        test_uif_blocks[test_uif_refills] = block;
    }
    ++test_uif_refills;
    ++*(uint32_t *)((unsigned char *)block + UIF_BANK_ENTRIES + 0x10); /* the camera's new pose in entry 0 */
    return 0;
}
static void test_uif_ui_move(void *self) {
    (void)self;
    ++test_uif_ui_calls;
    test_uif_extra_in_ui = InterlockedCompareExchange(&uif_extra, 0, 0);
    if (test_uif_word) {
        *test_uif_word = render_rng_step(*test_uif_word);
        *test_uif_word = render_rng_step(*test_uif_word);
    }
}
static void test_uif_reset(void) {
    uif_mode = UIF_OFF;
    uif_pins_checked = 0;
    uif_map_off = 0;
    uif_extra = 0;
    uif_stage = "off";
    uif_why = "-";
    uif_frames = uif_passes = uif_skip_menu = uif_skip_join = uif_skip_ui = uif_skip_state = uif_ui_calls =
            uif_ui_us_sum = uif_ui_us_max = 0;
    uif_maps = uif_map_skips = uif_refills = uif_map_faults = uif_map_us_sum = uif_rng_steps =
            uif_rng_unknown = uif_menu_steps = uif_nested = 0;
    memset(uif_map_frames, 0, sizeof(uif_map_frames));
    memset(uif_map_moved, 0, sizeof(uif_map_moved));
    memset(uif_age_sum_us, 0, sizeof(uif_age_sum_us));
    memset(uif_age_max_us, 0, sizeof(uif_age_max_us));
    uif_win_frames = uif_win_moved = uif_win_ui = uif_win_age_sum_us = 0;
    uif_win_start = uif_step_at = uif_map_at = 0;
    uif_seen_camera = NULL;
    uif_seen_valid = 0;
    memset(&uif_fn, 0, sizeof(uif_fn));
    test_uif_menu = 1;
    test_uif_moves = test_uif_refills = test_uif_ui_calls = test_uif_fault = 0;
    test_uif_word = NULL;
    memset(test_uif_moved, 0, sizeof(test_uif_moved));
    memset(test_uif_refilled, 0, sizeof(test_uif_refilled));
    memset(test_uif_blocks, 0, sizeof(test_uif_blocks));
}
/* The holomap's own step adds up to one step per step, whatever extra frames come between. */
static void test_uif_virtual(void) {
    const double T = 1.0 / 30.0, R = 1000.0;
    double before = 0, after = 0, last = R;
    /* The midstep (inside step N+1's frame, real time already R+T): the map to R + s T. */
    assert(uif_virtual(last, R + T, R, 0.5, T, &before, &after) && fabs((R + T - before) - 0.5 * T) < 1e-9 &&
           fabs(after - (R + 0.5 * T)) < 1e-12);
    last = after;
    double step_share = (R + T) - last;
    assert(fabs(step_share - 0.5 * T) < 1e-9); /* the step's own slot 3 then: the rest */
    /* Render-only frames between steps (real time stands still at R): 0.5 then 1.0 (clamped above 1). */
    last = R;
    assert(uif_virtual(last, R, R, 0.5, T, &before, &after) && fabs((R - before) - 0.5 * T) < 1e-9);
    last = after;
    assert(uif_virtual(last, R, R, 1.7, T, &before, &after) && fabs((R - before) - 0.5 * T) < 1e-9 &&
           fabs(after - (R + T)) < 1e-12);
    last = after;
    assert(!uif_virtual(last, R, R, 1.0, T, &before, &after)); /* already there */
    assert(fabs((R + T) - last) < 1e-12); /* the next step's own Move: nothing left (X4's floor skips it) */
    /* Nothing to do: the frame at the step's own time, a time far behind (the map just opened: the step's), not finite. */
    assert(!uif_virtual(R, R, R, 0.0, T, &before, &after));
    assert(!uif_virtual(0.0, R, R, 0.5, T, &before, &after));
    assert(!uif_virtual(R, R, R, NAN, T, &before, &after) &&
           !uif_virtual(NAN, R, R, 0.5, T, &before, &after) &&
           !uif_virtual(R, R, R, 0.5, 0.0, &before, &after));
    assert(!uif_virtual(R, R, R, -0.5, T, &before, &after)); /* a negative offset is the step's own time */
}
/* The UI pass's budget in a midstep. */
static void test_uif_budget(void) {
    assert(uif_ui_fits(0, 0, 0, 0, 0)); /* no tick: as ever */
    assert(uif_ui_fits(20000, 1200, 6500, 33333, 0)); /* a light step: 28.7 ms of 33.3 */
    assert(!uif_ui_fits(32500, 1200, 6500, 33333,
                        0)); /* live 2 Dec: the map's Lua does not fit a busy step */
    assert(uif_ui_fits(32000, 300, 0, 33333, 0)); /* no estimate yet: the first pass measures */
    assert(!uif_ui_fits(32100, 300, 0, 33333, 0));
    assert(!uif_ui_fits(10000, 1000, 1000, 33333, 35200)); /* behind: 28.4 steps a second */
}
static void test_uif_config(void) {
    unsigned saved_fps = rf_fps;
    test_uif_reset();
    rf_fps = 0;
    assert(!uif_configure(UIF_ON, 0) && uif_mode == UIF_OFF);
    rf_fps = 60;
    assert(!uif_configure(3, 0) && uif_configure(UIF_ON, 0) && uif_mode == UIF_ON &&
           !strcmp(uif_stage, "armed"));
    assert(uif_configure(UIF_ON, 1) && !uif_configure(UIF_OBSERVE, 1) && uif_configure(UIF_OBSERVE, 0) &&
           !strcmp(uif_stage, "observe"));
    assert(uif_configure(UIF_OFF, 0) && uif_mode == UIF_OFF);
    rf_fps = saved_fps;
    test_uif_reset();
}
/* Fake engine memory: a universe with three cameras (two of the map, one holomap; one of another class), the read bank,
 * the VBI table with slot 6's object. */
static __declspec(align(16)) unsigned char test_uif_universe[0x400], test_uif_camera[3][0x900],
        test_uif_controller[3][0x100], test_uif_holomap[0x500];
static void *test_uif_table[RF_SLOTS], *test_uif_ui_object[2];
static void test_uif_engine(void) {
    memset(test_uif_universe, 0, sizeof(test_uif_universe));
    memset(test_uif_camera, 0, sizeof(test_uif_camera));
    memset(test_uif_controller, 0, sizeof(test_uif_controller));
    memset(test_uif_holomap, 0, sizeof(test_uif_holomap));
    *(unsigned char **)(image + UIF_UNIVERSE) = test_uif_universe;
    *(uint64_t *)(test_uif_universe + UIF_CAMERA_COUNT) = 3;
    for (unsigned i = 0; i < 3; i++) {
        *(unsigned char **)(test_uif_universe + UIF_CAMERAS + 8u * i) = test_uif_camera[i];
        *(unsigned char **)(test_uif_camera[i] + UIF_CONTROLLER) = test_uif_controller[i];
        *(unsigned char **)test_uif_controller[i] =
                image + (i == 1 ? 0x2c2fb80u : UIF_MAP_CONTROLLER_VT); /* camera 1: the radar's class */
        *(unsigned char **)(test_uif_controller[i] + UIF_HOLOMAP) = test_uif_holomap;
        for (unsigned b = 0; b < 2; b++) { /* each bank: inline, one entry */
            unsigned char *block = test_uif_camera[i] + UIF_BANK + b * UIF_BANK_STRIDE;
            *(uint64_t *)(block + UIF_BANK_CAPACITY) = UIF_BANK_INLINE;
            *(uint64_t *)(block + UIF_BANK_COUNT) = 1;
        }
    }
    *(unsigned char **)test_uif_holomap = image + UIF_HOLOMAP_VT;
    *(void **)(test_uif_holomap + UIF_BEHAVIOR) = test_uif_universe;
    *(uint32_t *)(image + UIF_VIEW_INDEX) = 1;
    memset(test_uif_table, 0, sizeof(test_uif_table));
    test_uif_ui_object[0] = image + UIF_UI_VT;
    test_uif_table[UIF_UI_SLOT] = test_uif_ui_object;
    *(void **)(image + UIF_UI_VT + 8) = (void *)test_uif_ui_move;
    *(void ***)(image + TABLE_RVA) = test_uif_table;
    uif_fn.menu_shown = test_uif_menu_fn;
    uif_fn.holomap_move = test_uif_holomap_move;
    uif_fn.refill = test_uif_refill;
    uif_pins_checked = 1;
}
static void test_uif_engine_done(void) {
    *(void **)(image + UIF_UNIVERSE) = NULL;
    *(uint32_t *)(image + UIF_VIEW_INDEX) = 0;
    *(void **)(image + UIF_UI_VT + 8) = NULL;
    *(void **)(image + TABLE_RVA) = NULL;
    double zero = 0;
    memcpy(image + REAL_RVA, &zero, 8);
}
static void test_uif_pass(void) {
    DWORD saved_ui = ui_thread;
    unsigned saved_hz = gate_tick_hz, saved_fps = rf_fps;
    int saved_phase = boot_phase, saved_rng_mode = render_rng_mode;
    uint32_t saved_active = stats.active;
    uint64_t saved_state = render_rng_state;
    double saved_s = rmid_s;
    int64_t saved_start = rf_frame_start, saved_interval = rf_interval, saved_estimate = rf_estimate,
            saved_first = rf_gap_first;
    test_uif_reset();
    test_uif_engine();
    ui_thread = GetCurrentThreadId();
    gate_tick_hz = 30;
    rf_fps = 60;
    boot_phase = 3;
    stats.active = 1;
    render_rng_mode = RENDER_RNG_SPLIT;
    const double T = 1.0 / 30.0, R = 500.0;
    double real = R + T, last = R;
    memcpy(image + REAL_RVA, &real, 8);
    memcpy(test_uif_holomap + UIF_LAST, &last, 8);
    assert(uif_configure(UIF_ON, 0));
    uif_pins_checked = 1;
    const LONG64 saved_busy0 = rmid_busy_us, saved_window0 = rmid_window_mean_us;
    InterlockedExchange64(&rmid_busy_us, 0);
    InterlockedExchange64(&rmid_window_mean_us,
                          0); /* the configuration checks the pins anew: the fake image has none */
    volatile uint64_t word = 0x1111;
    const uint64_t render = 0x2222;
    render_rng_state = render;
    test_uif_word = &word;
    /* A step frame: X4 ran slots 3 and 6; only the measurement (and the menu's step counted). */
    uif_step_note();
    uif_frame(&word);
    assert(!test_uif_moves && !test_uif_refills && !test_uif_ui_calls && uif_menu_steps == 1 &&
           uif_map_frames[UIF_STEP] == 1 && !uif_map_moved[UIF_STEP]);
    assert(uif_map_at == uif_step_at && uif_step_at);
    /* The midstep of the next step (real time R+T, offset 0.5): the holomap once (two cameras share it) to R + T/2, both map
     * cameras' read banks refilled, the radar's camera left, slot 6 with the flag; the thread's word untouched, the render
     * stream advanced by the pass's three draws. */
    InterlockedExchange(&rf_frame_open, 1);
    InterlockedExchange(&rmid_open, 1);
    rmid_s = 0.5;
    uif_frame(&word);
    InterlockedExchange(&rmid_open, 0);
    InterlockedExchange(&rf_frame_open, 0);
    assert(test_uif_moves == 1 && test_uif_moved[0] == test_uif_holomap &&
           fabs((test_uif_real_seen - test_uif_last_seen) - 0.5 * T) < 1e-9);
    double now_last = 0;
    memcpy(&now_last, test_uif_holomap + UIF_LAST, 8);
    assert(fabs(now_last - (R + 0.5 * T)) < 1e-12);
    assert(!test_uif_extra_in_move && test_uif_scope_in_move == GetCurrentThreadId() &&
           test_uif_view_scope == VIEW_UI_VIEW && !rid_scope_thread);
    assert(test_uif_refills == 2 && test_uif_refilled[0] == test_uif_camera[0] &&
           test_uif_refilled[1] == test_uif_camera[2]);
    assert(test_uif_blocks[0] == test_uif_camera[0] + UIF_BANK + UIF_BANK_STRIDE &&
           test_uif_blocks[1] == test_uif_camera[2] + UIF_BANK + UIF_BANK_STRIDE);
    assert(test_uif_ui_calls == 1 && test_uif_extra_in_ui == 1 && !uif_extra);
    assert(word == 0x1111 && render_rng_state == render_rng_step(render_rng_step(render_rng_step(render))) &&
           uif_rng_steps == 3);
    assert(uif_passes == 1 && uif_maps == 1 && uif_refills == 2 && uif_map_frames[UIF_MID] == 1 &&
           uif_map_moved[UIF_MID] == 1 && uif_map_at >= uif_step_at);
    assert(uif_mid_ui == 1 && uif_ui_est_us < 1000000);
    { /* a busy step: the midstep moves the map, the UI waits (skips=budget) */
        const LONG64 saved_busy = rmid_busy_us;
        InterlockedExchange64(&rmid_busy_us, 40000);
        const double keep = 0;
        memcpy(test_uif_holomap + UIF_LAST, &keep, 8); /* the map's own time far behind: the step's */
        InterlockedExchange(&rf_frame_open, 1);
        InterlockedExchange(&rmid_open, 1);
        uif_frame(&word);
        InterlockedExchange(&rmid_open, 0);
        InterlockedExchange(&rf_frame_open, 0);
        assert(test_uif_ui_calls == 1 && uif_skip_budget == 1 && test_uif_refills == 4 && uif_passes == 2);
        InterlockedExchange64(&rmid_busy_us, saved_busy);
        test_uif_refills = 2;
        uif_passes = 1;
        uif_refills = 2;
        uif_map_skips = 0;
    }
    /* The step's own slot 3 then brings it the rest of the way (X4: real - last = T/2). */
    /* Render-only frames (real time stands still, slot 6 masked: its saved entry), the gap clock at 0.5 then 1.0. */
    real = R + T;
    last = R + T;
    memcpy(test_uif_holomap + UIF_LAST, &last, 8);
    test_uif_table[UIF_UI_SLOT] = NULL;
    rf_masked = 1;
    rf_table = (unsigned char *)test_uif_table;
    rf_saved[UIF_UI_SLOT] = test_uif_ui_object;
    const int64_t step = rf_freq() / 30;
    rf_gap_first = 1000 * rf_freq();
    rf_interval = step / 2;
    rf_estimate = step / 4;
    rf_frame_start = rf_gap_first;
    InterlockedExchange(&rf_frame_open, 1);
    uif_frame(&word);
    assert(test_uif_moves == 2 && fabs((test_uif_real_seen - test_uif_last_seen) - 0.5 * T) < 1e-6 &&
           /* the gap clock in counter units */ test_uif_ui_calls == 2 && uif_map_frames[UIF_RENDER] == 1);
    rf_frame_start = rf_gap_first + step / 2;
    uif_frame(&word);
    assert(test_uif_moves == 3 && fabs((test_uif_real_seen - test_uif_last_seen) - 0.5 * T) < 1e-6 &&
           test_uif_ui_calls == 3);
    rf_frame_start = rf_gap_first + step;
    uif_frame(&word); /* already at the step's end: no move, the bank and the UI as ever */
    assert(test_uif_moves == 3 && uif_map_skips == 1 && test_uif_refills == 8 && test_uif_ui_calls == 4);
    InterlockedExchange(&rf_frame_open, 0);
    rf_masked = 0;
    rf_table = NULL;
    rf_saved[UIF_UI_SLOT] = NULL;
    test_uif_table[UIF_UI_SLOT] = test_uif_ui_object;
    /* No fullscreen menu: the map's part while a map camera is listed, no UI; without both, nothing. */
    const unsigned refills_before = test_uif_refills;
    test_uif_menu = 0;
    InterlockedExchange(&rf_frame_open, 1);
    uif_frame(&word);
    assert(test_uif_ui_calls == 4 && test_uif_refills == refills_before + 2);
    test_uif_menu = 1;
    uif_frame(&word);
    assert(test_uif_ui_calls == 5);
    test_uif_menu = 0;
    *(uint64_t *)(test_uif_universe + UIF_CAMERA_COUNT) = 0;
    uif_frame(&word);
    assert(test_uif_ui_calls == 5 && uif_skip_menu == 1);
    *(uint64_t *)(test_uif_universe + UIF_CAMERA_COUNT) = 3;
    test_uif_menu = 1;
    /* A joiner catching up: nothing. */
    const uint64_t saved_based = join_rx.based, saved_handover = join_rx.handover;
    join_rx.based = 1;
    join_rx.handover = UINT64_MAX;
    uif_frame(&word);
    assert(test_uif_ui_calls == 5 && uif_skip_join == 1);
    join_rx.based = saved_based;
    join_rx.handover = saved_handover;
    /* A bank index X4 never has: nothing. */
    *(uint32_t *)(image + UIF_VIEW_INDEX) = 7;
    uif_frame(&word);
    assert(test_uif_ui_calls == 5 && uif_skip_state == 1);
    *(uint32_t *)(image + UIF_VIEW_INDEX) = 1;
    /* 'observe': measured, never run. */
    uif_mode = UIF_OBSERVE;
    const unsigned moves = test_uif_moves;
    const uint64_t measured = uif_map_frames[UIF_RENDER];
    uif_frame(&word);
    assert(test_uif_moves == moves && test_uif_ui_calls == 5 && uif_map_frames[UIF_RENDER] == measured + 1);
    uif_mode = UIF_ON;
    /* A fault in the holomap's Move: the map part off for the session (why=map_fault), the UI pass goes on. */
    real = R + 2 * T;
    memcpy(image + REAL_RVA, &real, 8);
    last = R + T;
    memcpy(test_uif_holomap + UIF_LAST, &last, 8);
    rf_frame_start = rf_gap_first;
    test_uif_fault = 1;
    uif_frame(&word);
    test_uif_fault = 0;
    assert(uif_map_faults == 1 && uif_map_off && !strcmp(uif_why, "map_fault") && test_uif_ui_calls == 6 &&
           !rid_scope_thread && word == 0x1111);
    const unsigned refills = test_uif_refills;
    uif_frame(&word);
    assert(test_uif_refills == refills && test_uif_ui_calls == 7);
    InterlockedExchange(&rf_frame_open, 0);
    /* Not the MoveWorker, or no session: nothing at all. */
    const uint64_t frames = uif_map_frames[UIF_STEP];
    ui_thread = 0;
    uif_frame(&word);
    assert(uif_map_frames[UIF_STEP] == frames);
    ui_thread = GetCurrentThreadId();
    stats.active = 0;
    uif_frame(&word);
    assert(uif_map_frames[UIF_STEP] == frames);
    stats.active = 1;
    /* The status row, then its window starts again. */
    char row[1280];
    assert(uif_status(row, sizeof(row)) && strstr(row, "mode=on") && strstr(row, "why=map_fault") &&
           strstr(row, "map_off=1") && strstr(row, "map=1/") && strstr(row, "ui_calls=7") &&
           strstr(row, "rng_steps="));
    assert(!uif_win_frames && !uif_win_moved && !uif_win_ui && uif_status(row, sizeof(row)) &&
           strstr(row, "win_frames=0"));
    /* A late permit alone can draw the HUD (presentation/ui/stall_ui.h), without a map or menu. It may not
     * run a regular UI tick, move a camera, or touch the simulation stream. */
    test_uif_menu = 0;
    *(uint64_t *)(test_uif_universe + UIF_CAMERA_COUNT) = 0;
    InterlockedExchange(&rf_frame_open, 1);
    stall_notice = 1;
    stall_before_render(8000, 3000, 0);
    uif_frame(&word);
    assert(!stall_frame.draw && test_uif_ui_calls == 7);
    stall_before_render(8000, 1999, 1);
    uif_frame(&word);
    assert(!stall_frame.draw && test_uif_ui_calls == 7);
    stall_before_render(8000, 2000, 1);
    uif_frame(&word);
    assert(stall_frame.wait_ms == 2000 && test_uif_ui_calls == 8 && test_uif_extra_in_ui && !uif_extra);
    assert(word == 0x1111 && test_uif_refills == refills);
    InterlockedExchange(&rmid_open, 1);
    uif_frame(&word);
    InterlockedExchange(&rmid_open, 0);
    assert(test_uif_ui_calls == 8);
    stall_end_gap();
    stall_notice = 0;
    uif_frame(&word);
    assert(!stall_frame.draw && test_uif_ui_calls == 8);
    InterlockedExchange(&rf_frame_open, 0);
    uif_restore();
    assert(!strcmp(uif_stage, "stopped"));
    InterlockedExchange64(&rmid_busy_us, saved_busy0);
    InterlockedExchange64(&rmid_window_mean_us, saved_window0);
    test_uif_engine_done();
    test_uif_reset();
    ui_thread = saved_ui;
    gate_tick_hz = saved_hz;
    rf_fps = saved_fps;
    boot_phase = saved_phase;
    stats.active = saved_active;
    render_rng_mode = saved_rng_mode;
    render_rng_state = saved_state;
    rmid_s = saved_s;
    rf_frame_start = saved_start;
    rf_interval = saved_interval;
    rf_estimate = saved_estimate;
    rf_gap_first = saved_first;
}
/* The probe-facing flag: 1 only inside the UI part of a pass (the test's slot 6 sees it), 0 after, also after an exception. */
static DWORD test_uif_filter(void) {
    return EXCEPTION_EXECUTE_HANDLER;
}
static void test_uif_throwing_move(void *self) {
    (void)self;
    assert(uif_extra == 1);
    RaiseException(0xe0000001u, 0, 0, NULL);
}
static void test_uif_flag(void) {
    test_uif_reset();
    static void *vtable[2] = {NULL, (void *)test_uif_throwing_move};
    void *object[1] = {vtable};
    int caught = 0;
    __try {
        uif_ui_pass(object);
    } __except (test_uif_filter()) {
        caught = 1;
    }
    assert(caught && !uif_extra && !uif_ui_calls);
    test_uif_reset();
}
/* The waiting HUD's input snapshot (presentation/ui/stall_ui.h): button downs and menu keys only. */
static void test_stall_feedback(void) {
    stall_press p = {0};
    MSG m = {0};
    m.message = WM_LBUTTONDOWN;
    m.lParam = MAKELPARAM(320, 540);
    m.time = 0xfffffff0u;
    stall_press_note(&p, &m, stall_button(&m), 1280, 720);
    assert(p.kind == STALL_LEFT && p.serial == 1 && p.x == 0.25 && p.y == 0.75);
    /* Even a complete tap between frames is visible. The Windows message clock wrapped. */
    m.message = WM_LBUTTONUP;
    assert(!stall_button(&m));
    stall_picture pic = stall_snapshot(0, 1, 4, 2500, &p, 0);
    assert(!pic.wait_ms && pic.press.kind == STALL_LEFT && pic.draw);
    assert(!stall_snapshot(0, 0, 4, 2500, &p, 0).draw);
    assert(!stall_snapshot(0, 1, 4, 19, &p, 0).draw); /* from before the gap */
    assert(!stall_snapshot(1, 0, 4, 2200, &p, 0).press.kind);
    pic = stall_snapshot(0, 1, p.at + STALL_FLASH_MS, 2500, &p, 1);
    assert(pic.draw && !pic.press.kind && !stall_snapshot(0, 1, p.at + STALL_FLASH_MS, 2500, &p, 0).draw);
    m.message = WM_RBUTTONDOWN;
    assert(stall_button(&m) == STALL_RIGHT);
    m.lParam = MAKELPARAM(1280, 50);
    stall_press_note(&p, &m, stall_button(&m), 1280, 720);
    assert(p.serial == 1); /* outside the client area */
    m.message = WM_KEYDOWN;
    m.wParam = VK_ESCAPE;
    m.lParam = 0;
    stall_press_note(&p, &m, stall_button(&m), 0, 0);
    pic = stall_snapshot(1, 1, 4, 2100, &p, 0);
    assert(pic.wait_ms == 2100 && pic.press.kind == STALL_MENU && pic.press.serial == 2 && p.x < 0);
    m.lParam = 1u << 30;
    assert(!stall_button(&m));
    m.lParam = 0;
    m.wParam = 'A';
    assert(!stall_button(&m));
    m.wParam = VK_RETURN;
    assert(stall_button(&m) == STALL_ACCEPT);
    m.message = WM_KEYUP;
    assert(!stall_button(&m));
}
static void test_ui_frames(void) {
    test_stall_feedback();
    test_uif_virtual();
    test_uif_budget();
    test_uif_config();
    test_uif_pass();
    test_uif_flag();
    printf("ui frames: the map's step to the frame's time over whole steps, the pass (maps once each, read bank, slot 6 flagged, render "
           "stream), what it skips, a holomap fault, the measurement PASS\n");
}
/* With X4.exe: the pinned functions and the layout the module relies on. */
static void test_ui_frames_native_image(const char *path) {
    unsigned char *prior = image;
    int saved = uif_pins_checked;
    __typeof__(uif_fn) saved_fn = uif_fn;
    const char *saved_stage = uif_stage, *saved_why = uif_why;
    image = test_pmath_map(path);
    uif_pins_checked = 0;
    memset(&uif_fn, 0, sizeof(uif_fn));
    assert(uif_pins());
    hbox_pins_checked = 0;
    assert(hbox_pins());
    hbox_pins_checked = 0;
    memset(&hbox_fn, 0,
           sizeof(hbox_fn)); /* presentation/ui/hud_boxes.h: X4's scene update and camera pre-pass */
    assert(uif_fn.menu_shown == (uif_menu_fn)(void *)(X4P(UIF_MENU_SHOWN)) &&
           uif_fn.refill == (uif_refill_fn)(void *)(X4P(UIF_REFILL)));
    int32_t d;
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    /* The holomap's Move: X4's real time, the step against +0x2c8, +0x2c8 = real time at its end, then Positional::Move. */
    memcpy(&d,X4P(0xe18f5a),4);assert(X4REL(0xe18f5eu,d)==REAL_RVA);
    static const unsigned char sub_last[]={0xf2,0x0f,0x5c,0x83,0xc8,0x02,0x00,0x00},cmp_behavior[]={0x48,0x83,0xbb,0xc0,0x02,0x00,0x00,0x00},
        store_last[]={0xf2,0x0f,0x11,0xbb,0xc8,0x02,0x00,0x00};
    assert(!memcmp(X4P(0xe18f6f),sub_last,8) && !memcmp(X4P(0xe18f83),cmp_behavior,8) && !memcmp(X4P(0xe1914a),store_last,8));
    // clang-format on
    assert(X4P(0xe1916a)[0] == 0xe9);
    memcpy(&d, X4P(0xe1916b), 4);
    assert(X4REL(0xe1916fu, d) == 0x748120u);
    /* The per-camera refill call: the bank block camera+0x30+index*0x2b0 into 0x9799f0. */
    static const unsigned char bank[] = {0x48, 0x69, 0xd0, 0xb0, 0x02, 0x00, 0x00, 0x48, 0x83, 0xc2, 0x30};
    assert(!memcmp(X4P(0x979d0e), bank, sizeof(bank)) && X4P(0x979d1c)[0] == 0xe8);
    memcpy(&d, X4P(0x979d1d), 4);
    assert(X4REL(0x979d21u, d) == UIF_REFILL);
    /* UniverseFrameUpdate's camera loop over Universe+0x2c0 (count +0x3c0), each through 0x979ce0. */
    assert(*(uint32_t *)(X4P(0x9fe560)) == UIF_CAMERA_COUNT && X4P(0x9fe573)[0] == 0xe8);
    /* The map camera's controller and the CUIController's XVbiHandler slot 1 (the UI move, before any gate entry). */
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    void *slot=NULL;memcpy(&slot,X4P(UIF_MAP_CONTROLLER_VT)+49u*8u,8);assert(slot==(void*)(X4P(0xda25a0u)));
    memcpy(&slot,X4P(UIF_UI_VT)+8u,8);assert(slot==(void*)(X4P(0xb3bad0u)));
    /* The cursor the holomap reads (XIn::Mouse x/y) is written by X4's window procedure on the main thread. */
    static const unsigned char cursor[]={0x89,0x8b,0x48,0x02,0x00,0x00,0x89,0x93,0x4c,0x02,0x00,0x00};
    assert(!memcmp(X4P(0x12aeb01),cursor,sizeof(cursor)));
    // clang-format on
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    uif_pins_checked = saved;
    uif_fn = saved_fn;
    uif_stage = saved_stage;
    uif_why = saved_why;
    printf("pinned native image ui frames verified (the fullscreen test, the holomap's Move and its time, the refill and the bank, the camera list, the cursor)\n");
}
