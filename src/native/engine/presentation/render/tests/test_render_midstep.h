/* native_gate_render_midstep (presentation/render/render_midstep.h): the configuration, the due-time plan and its display offset,
 * the present-interval histogram, the main loop's wait site on fake image memory, and the whole handshake with two real
 * threads (the test thread as the MoveWorker after its pathing join, a second one in the main loop's wait) on fake engine
 * memory with stand-in X4 functions; with X4.exe the pinned sites and the addresses the module replays. No X4 code runs. */
static __declspec(align(16)) unsigned char test_rmid_frame[0x300];
static void *test_rmid_table[RF_SLOTS], *test_rmid_vtable[4], *test_rmid_object[2];
static unsigned test_rmid_slot10_calls, test_rmid_flushes, test_rmid_resets, test_rmid_destroys,
        test_rmid_begins, test_rmid_draws_seen, test_rmid_presents_seen;
static uint64_t test_rmid_issued_seen;
static LONG test_rmid_open_seen, test_rmid_rf_seen, test_rmid_issued_main;
static void *test_rmid_reset_arg;
static int64_t test_rmid_present_at;
static volatile LONG test_rmid_main_result = -1, test_rmid_main_stop, test_rmid_main_ready;
static void test_rmid_slot10(void *self) {
    (void)self;
    ++test_rmid_slot10_calls;
    test_rmid_issued_seen = stats.issued;
    test_rmid_open_seen = InterlockedCompareExchange(&rmid_open, 0, 0);
    test_rmid_rf_seen = InterlockedCompareExchange(&rf_frame_open, 0, 0);
}
static void test_rmid_flush(void) {
    ++test_rmid_flushes;
}
static void test_rmid_reset(void *half) {
    ++test_rmid_resets;
    test_rmid_reset_arg = half;
}
static void test_rmid_destroy(void *queue) {
    (void)queue;
    ++test_rmid_destroys;
}
static void test_rmid_begin(void) {
    ++test_rmid_begins;
}
static unsigned char test_rmid_draw(void *frame, unsigned char flag) {
    assert(frame == test_rmid_frame && flag == 1);
    ++test_rmid_draws_seen;
    return 1;
}
static void test_rmid_present_fn(void *frame, unsigned char drawn, int zero) {
    assert(frame == test_rmid_frame && drawn == 1 && zero == 0);
    ++test_rmid_presents_seen;
    test_rmid_present_at = rf_qpc();
}
static void test_rmid_reset_state(void) {
    rmid_armed = rmid_installed = rmid_failed = 0;
    rmid_restored = 1;
    rmid_pins_checked = 0;
    rmid_failures = 0;
    rmid_active = 0;
    rmid_state = RMID_IDLE;
    rmid_stage = "off";
    rmid_why = "-";
    rmid_skip = "-";
    rmid_tick = UINT64_MAX;
    rmid_step_start = rmid_due = rmid_estimate = 0;
    rmid_draw_pending = 0;
    rmid_steps = rmid_frames = rmid_cancels = rmid_flips = rmid_draws = rmid_early_done = 0;
    rmid_skip_ready = rmid_skip_join = rmid_skip_busy = rmid_skip_streamline = rmid_skip_throttle =
            rmid_skip_gfx = rmid_skip_late = 0;
    rmid_waits = rmid_wait_ready = rmid_wait_done = rmid_wait_timeout = rmid_wait_foreign = 0;
    memset(rmid_presents, 0, sizeof(rmid_presents));
    memset(rmid_hist, 0, sizeof(rmid_hist));
    memset(rmid_hist_win, 0, sizeof(rmid_hist_win));
    rmid_interval_max_us = rmid_interval_win_max_us = rmid_interval_n = rmid_interval_win_n =
            rmid_interval_sum_us = rmid_interval_win_sum_us = 0;
    rmid_win_steps = rmid_win_frames = rmid_step_period_sum_us = rmid_step_period_n =
            rmid_step_period_max_us = 0;
    rmid_last_present = rmid_last_step_start = 0;
    rmid_period = 0;
    InterlockedExchange64(&rmid_unit, 0);
    rmid_deferred = 0;
    rmid_deferred_draws = rmid_deferred_forced = rmid_step_index = 0;
    memset(rmid_period_ph, 0, sizeof(rmid_period_ph));
    memset(rmid_unit_ph, 0, sizeof(rmid_unit_ph));
    InterlockedExchange64(&rmid_period_cur, 0);
    InterlockedExchange64(&rmid_unit_gap, 0);
    test_rmid_slot10_calls = test_rmid_flushes = test_rmid_resets = test_rmid_destroys = test_rmid_begins =
            test_rmid_draws_seen = test_rmid_presents_seen = 0;
    rmid_busy_us = rmid_busy_mean_us = rmid_step_mid_us = rmid_window_mean_us = 0;
    rmid_skip_budget = rmid_skip_behind = rmid_predict_us = rmid_busy_notes = 0;
    memset(rmid_window, 0, sizeof(rmid_window));
    rmid_window_sum_us = 0;
    rmid_window_n = rmid_window_at = rmid_window_size = 0;
}
/* Adaptive: the midstep drawn unless the game is clearly behind (the last second's step rate more than 5% under the tick
 * rate) or the last step alone was over the tick; the window and the busy time from the periods at the step starts. */
static void test_rmid_adaptive(void) {
    const char *why = "-";
    assert(rmid_fits(0, 0, 0, &why)); /* no tick: as before */
    assert(rmid_fits(0, 33333, 0, &why) && !strcmp(why, "-")); /* no data yet: drawn */
    assert(rmid_fits(31000, 33333, 34000,
                     &why)); /* a busy step at 29.4 steps per second: drawn (the first rule skipped it) */
    assert(rmid_fits(33333, 33333, 35000, &why)); /* 28.57 per second, the step just fits */
    assert(rmid_fits(34000, 33333, 34000, &why)); /* a step a little over the tick is no stall: drawn */
    assert(rmid_fits(41666, 33333, 34000, &why)); /* 1.25 x the tick: still drawn */
    assert(!rmid_fits(41700, 33333, 34000, &why) &&
           !strcmp(why, "budget")); /* a stall step: its work alone over 1.25 x the tick */
    why = "-";
    assert(!rmid_fits(20000, 33333, 35200, &why) && !strcmp(why, "behind")); /* 28.4 per second: behind */
    /* The window: the last second's periods (gate_tick_hz of them), its mean once it holds 8. */
    test_rmid_reset_state();
    for (unsigned i = 0; i < 7; i++) {
        rmid_window_note(34000, 30);
    }
    assert(rmid_window_n == 7 && rmid_window_mean_us == 0);
    rmid_window_note(34000, 30);
    assert(rmid_window_mean_us == 34000);
    for (unsigned i = 0; i < 30; i++) {
        rmid_window_note(36000, 30);
    }
    assert(rmid_window_n == 30 && rmid_window_mean_us == 36000); /* the window rolled over */
    for (unsigned i = 0; i < 15; i++) {
        rmid_window_note(33000, 30);
    }
    assert(rmid_window_mean_us == 34500 && rmid_window_sum_us == 15ull * 36000 + 15ull * 33000);
    char row[2048];
    assert(rmid_status(row, sizeof(row)) && strstr(row, "rate_x100=2898 window_n=30"));
    rmid_window_note(50000, 20);
    assert(rmid_window_n == 1 && rmid_window_size == 20 && rmid_window_mean_us == 0); /* another rate: anew */
    test_rmid_reset_state();
    /* The busy note: the period less the pace hold, the permit wait and the step's midstep; a moving mean of a quarter. */
    test_rmid_reset_state();
    rmid_busy_note(33333, 10000, 500, 2000);
    assert(rmid_busy_us == 20833 && rmid_busy_mean_us == 20833 && rmid_busy_notes == 1);
    rmid_busy_note(33333, 0, 0, 0);
    assert(rmid_busy_us == 33333 && rmid_busy_mean_us == 23958);
    rmid_busy_note(1000, 600, 500, 0);
    assert(rmid_busy_us == 0 && rmid_busy_mean_us == 17968); /* more idle than period: none */
    /* At the step's start: this tick's holds and the last step's midstep (taken: one note per step); a stall notes nothing. */
    unsigned saved_hz = gate_tick_hz;
    uint64_t saved_pace = gate_pace_us, saved_wait = ft_wait;
    const int64_t f = rf_freq(), t0 = 1000 * f;
    gate_tick_hz = 30;
    test_rmid_reset_state();
    rmid_step_begin(t0);
    assert(!rmid_busy_notes); /* the first step: no period yet */
    gate_pace_us = 3000;
    ft_wait = 1000;
    rmid_step_mid_us = 2500;
    rmid_step_begin(t0 + f * 33 / 1000);
    assert(rmid_busy_notes == 1 && rmid_busy_us == 26500 && rmid_step_mid_us == 0 && rmid_window_n == 1);
    rmid_step_mid_us = 777;
    rmid_step_begin(t0 + f * 33 / 1000 + 9 * f / 30);
    assert(rmid_busy_notes == 1 && rmid_busy_us == 26500 && rmid_step_mid_us == 0 &&
           rmid_window_n == 1); /* a stall: no note, the midstep cleared */
    gate_tick_hz = saved_hz;
    gate_pace_us = saved_pace;
    ft_wait = saved_wait;
    test_rmid_reset_state();
}
static void test_rmid_config(void) {
    unsigned saved_fps = rf_fps;
    test_rmid_reset_state();
    rf_fps = 0;
    assert(!rmid_configure(1, 0) && !rmid_armed);
    rf_fps = 60;
    assert(!rmid_configure(2, 0) && rmid_configure(1, 0) && rmid_armed && !strcmp(rmid_stage, "armed"));
    assert(rmid_configure(1, 1) && !rmid_configure(0, 1) && rmid_armed);
    assert(rmid_configure(0, 0) && !rmid_armed);
    rf_fps = saved_fps;
    test_rmid_reset_state();
}
static void test_rmid_plan(void) {
    unsigned saved_hz = gate_tick_hz;
    int64_t saved_interval = rf_interval;
    const int64_t f = rf_freq(), ms = f / 1000, t0 = 1000 * f;
    gate_tick_hz = 30;
    rf_interval = f / 60;
    InterlockedExchange64(&rmid_busy_mean_us, 0);
    rf_last_gap =
            0; /* no light step, no gap before it: the pacing's own cases are presentation/render/tests/test_render_smooth.h's */
    /* After a 12 ms join with a 2 ms estimate: drawn one frame interval after the step's FrameTick, half a step on. */
    rmid_step_start = t0;
    rmid_estimate = 2 * ms;
    assert(rmid_due_plan(t0 + 12 * ms) && rmid_due == t0 + f / 60 && fabs(rmid_s - 0.5) < 1e-4 &&
           rmid_present == rmid_due);
    /* A long join: as soon as the frame is ready, its offset after that. */
    assert(rmid_due_plan(t0 + 20 * ms) && rmid_due == t0 + 22 * ms && fabs(rmid_s - 0.66) < 1e-4);
    /* Ready less than half a frame interval before the next step's picture: none (late). */
    assert(!rmid_due_plan(t0 + 24 * ms));
    rmid_estimate = 0;
    assert(rmid_due_plan(t0 + 22 * ms) && rmid_due == t0 + 24 * ms); /* no estimate yet: 2 ms */
    /* Steps slower than the tick (35 ms): half their period, the late limit from it too. */
    rmid_period = 35 * ms;
    rmid_estimate = 2 * ms;
    assert(rmid_due_plan(t0 + 12 * ms) && rmid_due == t0 + 35 * ms / 2);
    assert(rmid_due_plan(t0 + 24 * ms) && rmid_due == t0 + 26 * ms && !rmid_due_plan(t0 + 26 * ms));
    rmid_period = 20 * ms;
    assert(rmid_due_plan(t0 + 12 * ms) &&
           rmid_due == t0 + f / 60); /* faster than the tick: the tick's half */
    rmid_period = 0;
    rmid_step_start = 0;
    assert(!rmid_due_plan(t0));
    gate_tick_hz = 0;
    rmid_step_start = t0;
    assert(!rmid_due_plan(t0));
    gate_tick_hz = saved_hz;
    rf_interval = saved_interval;
    rmid_step_start = rmid_estimate = rmid_due = 0;
}
static void test_rmid_presents(void) {
    unsigned saved_hz = gate_tick_hz;
    gate_tick_hz = 30;
    test_rmid_reset_state();
    for (unsigned i = 0; i < 98; i++) {
        rmid_interval_note(i < 60 ? 16000 : 17000); /* 60 at 16 ms, 38 at 17 ms */
    }
    rmid_interval_note(33000);
    rmid_interval_note(150000); /* a long one, one beyond the histogram */
    assert(rmid_interval_n == 100 && rmid_interval_max_us == 150000);
    assert(rmid_percentile(rmid_hist, rmid_interval_n, 500) == 16250 &&
           rmid_percentile(rmid_hist, rmid_interval_n, 900) == 17250);
    assert(rmid_percentile(rmid_hist, rmid_interval_n, 990) == 33250 &&
           rmid_percentile(rmid_hist, rmid_interval_n, 1000) == (RMID_BINS + 1) * RMID_BIN_US);
    assert(!rmid_percentile(rmid_hist, 0, 500));
    rmid_step_begin(1000);
    rmid_step_begin(1000 + rf_freq() / 30);
    rmid_present_mark(RMID_PRESENT_STEP);
    rmid_present_mark(RMID_PRESENT_MID);
    rmid_present_mark(7);
    assert(rmid_presents[0] == 1 && rmid_presents[2] == 1 && rmid_step_period_n == 1 &&
           rmid_step_period_max_us >= 33000 && rmid_interval_n == 101);
    assert(rmid_period == rf_freq() / 30);
    char out[640];
    assert(rmid_present_status(out, sizeof(out)) && strstr(out, "presents=1/0/1") &&
           strstr(out, "win_n=101") && strstr(out, "win_per_step_x100=100"));
    assert(!rmid_interval_win_n && !rmid_win_steps && rmid_interval_n == 101); /* the window starts again */
    assert(rmid_present_status(out, sizeof(out)) && strstr(out, "win_n=0") && strstr(out, "p50_us=16250"));
    rmid_step_begin(1000 + rf_freq());
    assert(rmid_period == rf_freq() / 30); /* a stall is no period */
    test_rmid_reset_state();
    gate_tick_hz = saved_hz;
}
/* The main loop's wait call on fake image memory: the displacement into our page and back, by CAS. */
static void test_rmid_site(void) {
    test_rmid_reset_state();
    unsigned char saved[16];
    memcpy(saved, X4P(((RMID_WAIT_SITE + 2) & ~15u)), 16);
    int32_t d = rmid_disp_to(X4P(RMID_WAIT_IAT));
    X4P(RMID_WAIT_SITE)[0] = 0xff;
    X4P(RMID_WAIT_SITE + 1)[0] = 0x15;
    memcpy(X4P(RMID_WAIT_SITE) + 2, &d, 4);
    DWORD saved_main = main_thread;
    main_thread = GetCurrentThreadId();
    assert(rmid_site_state() == 0);
    rmid_pins_checked = -1;
    assert(!rmid_install() && rmid_failed);
    test_rmid_reset_state(); /* pins first */
    rmid_pins_checked = 1;
    rmid_armed = 1;
    assert(rmid_install() && rmid_installed && rmid_site_state() == 1 && rmid_active &&
           *(void **)rmid_page == (void *)rmid_wait && rmid_check());
    assert(rmid_install()); /* once */
    int32_t now;
    memcpy(&now, X4P(RMID_WAIT_SITE) + 2, 4);
    assert(X4P(RMID_WAIT_SITE) + 6 + now == rmid_page);
    rmid_restore();
    assert(!rmid_installed && rmid_restored && rmid_site_state() == 0 && !rmid_active);
    /* A foreign displacement: the check fails, the restore leaves it. */
    assert(rmid_install());
    int32_t foreign = d + 64;
    assert(rmid_site_swap(rmid_disp_to(rmid_page), foreign) && !rmid_check() && rmid_failed);
    rmid_restore();
    assert(rmid_site_state() == -1 && !rmid_restored);
    memcpy(X4P(RMID_WAIT_SITE) + 2, &d, 4);
    memcpy(X4P(((RMID_WAIT_SITE + 2) & ~15u)), saved, 16);
    main_thread = saved_main;
    test_rmid_reset_state();
}
static DWORD WINAPI test_rmid_main(void *arg) {
    HANDLE sem = (HANDLE)arg;
    main_thread = GetCurrentThreadId();
    InterlockedExchange(&test_rmid_main_ready, 1);
    for (unsigned i = 0; i < 2000 && !InterlockedCompareExchange(&test_rmid_main_stop, 0, 0); i++) {
        DWORD got = rmid_wait(sem, 16);
        if (got == WAIT_OBJECT_0) {
            InterlockedExchange(&test_rmid_main_result, 0);
            test_rmid_issued_main = (LONG)stats.issued;
            return 0;
        }
        assert(got == WAIT_TIMEOUT);
    }
    InterlockedExchange(&test_rmid_main_result, 1);
    return 0;
}
static void test_rmid_engine(HANDLE sem) {
    memset(test_rmid_frame, 0, sizeof(test_rmid_frame));
    test_rmid_frame[RMID_FRAME_RENDER] = 1;
    *(unsigned char **)(X4P(RMID_FRAME)) = test_rmid_frame;
    *(uint32_t *)(X4P(RMID_GFX_FLAGS)) = 0;
    *(void **)(X4P(RMID_MOVEWORKER)) = test_rmid_frame;
    *(void **)(X4P(RMID_STREAMLINE)) = NULL;
    *(void **)(X4P(RMID_FRAMEGEN)) = NULL;
    X4P(RMID_THROTTLE)[0] = 0;
    *(void **)(X4P(RMID_UNIVERSE)) = NULL;
    *(HANDLE *)(X4P(RMID_SEM_DONE)) = sem;
    *(int32_t *)(X4P(RMID_LIST_INDEX)) = 0;
    *(void **)(X4P(RMID_VIDEO)) = NULL;
    memset(test_rmid_table, 0, sizeof(test_rmid_table));
    test_rmid_vtable[1] = (void *)test_rmid_slot10;
    test_rmid_object[0] = test_rmid_vtable;
    test_rmid_table[RF_RENDER_SLOT] = test_rmid_object;
    *(void ***)(X4P(TABLE_RVA)) = test_rmid_table;
    memset(X4P(RMID_SCRATCH), 0x5a, RMID_SCRATCH_BYTES);
    rmid_fn.flush = test_rmid_flush;
    rmid_fn.reset = test_rmid_reset;
    rmid_fn.destroy = test_rmid_destroy;
    rmid_fn.prepass = test_rmid_destroy;
    rmid_fn.begin = test_rmid_begin;
    rmid_fn.draw = test_rmid_draw;
    rmid_fn.present = test_rmid_present_fn;
}
static void test_rmid_engine_done(void) {
    *(void **)(X4P(RMID_FRAME)) = NULL;
    *(void **)(X4P(RMID_MOVEWORKER)) = NULL;
    *(HANDLE *)(X4P(RMID_SEM_DONE)) = NULL;
    *(void **)(X4P(TABLE_RVA)) = NULL;
    *(int32_t *)(X4P(RMID_LIST_INDEX)) = 0;
    memset(X4P(RMID_SCRATCH), 0, RMID_SCRATCH_BYTES);
    memset(&rmid_fn, 0, sizeof(rmid_fn));
}
/* The handshake with two threads: parked main thread, the frame drawn, the flip, the draw at its due time. */
static void test_rmid_handshake(void) {
    HANDLE sem = CreateSemaphoreW(NULL, 0, 4, NULL);
    assert(sem);
    DWORD saved_ui = ui_thread, saved_main = main_thread;
    unsigned saved_hz = gate_tick_hz, saved_fps = rf_fps;
    int saved_phase = boot_phase;
    uint64_t saved_issued = stats.issued;
    uint32_t saved_active = stats.active;
    int64_t saved_interval = rf_interval;
    LONG saved_ready = rf_ready_flag;
    test_rmid_reset_state();
    test_rmid_engine(sem);
    rf_last_gap = 0;
    if (!rmid_ready_event) {
        rmid_ready_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    }
    if (!rmid_flipped_event) {
        rmid_flipped_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    }
    ui_thread = GetCurrentThreadId();
    gate_tick_hz = 30;
    rf_fps = 60;
    boot_phase = 3;
    stats.active = 1;
    stats.issued = 41;
    rf_interval = rf_freq() / 60;
    InterlockedExchange(&rf_ready_flag, 1);
    rmid_armed = 1;
    InterlockedExchange(&rmid_active, 1);
    /* The main thread is not waiting: skipped, counted. */
    rmid_step_start = rf_qpc();
    rmid_after_join();
    assert(rmid_skip_busy == 1 && !test_rmid_slot10_calls && !strcmp(rmid_skip, "main_busy"));
    rmid_after_join();
    assert(rmid_steps == 1 && !strcmp(rmid_skip, "once")); /* one per step */
    /* Render-only frames not ready / a pending graphics change / Streamline: skipped. */
    stats.issued = 42;
    InterlockedExchange(&rf_ready_flag, 0);
    rmid_after_join();
    assert(rmid_skip_ready == 1);
    InterlockedExchange(&rf_ready_flag, 1);
    stats.issued = 43;
    *(uint32_t *)(X4P(RMID_GFX_FLAGS)) = RMID_GFX_PENDING;
    rmid_after_join();
    assert(rmid_skip_gfx == 1);
    *(uint32_t *)(X4P(RMID_GFX_FLAGS)) = 0;
    static unsigned char helper[0x40], inner[8] = {1, 0, 0, 1, 1};
    *(unsigned char **)(helper + 0x30) = inner; /* Reflex / DLSS-G paths */
    stats.issued = 44;
    *(void **)(X4P(RMID_STREAMLINE)) = helper;
    rmid_after_join();
    assert(rmid_skip_streamline == 1);
    *(void **)(X4P(RMID_STREAMLINE)) = NULL;
    /* Adaptive: a stall step (45 ms of its own work, over 1.25 x the 33.3 ms tick), or the last second's steps at 28.2 per second. */
    InterlockedExchange64(&rmid_busy_us, 45000);
    InterlockedExchange64(&rmid_busy_mean_us, 30000);
    rmid_estimate = rf_freq() * 24 / 10000;
    stats.issued = 144;
    rmid_step_start = rf_qpc();
    rmid_after_join();
    assert(rmid_skip_budget == 1 && !strcmp(rmid_skip, "budget") && rmid_predict_us >= 48300 &&
           rmid_predict_us <= 48500 && !test_rmid_slot10_calls);
    /* (a window that is not in front; with the pacing 'front' the window in front draws it there: presentation/render/tests/test_render_smooth.h) */
    const unsigned saved_focused = rf_focused;
    rf_focused = 0;
    InterlockedExchange64(&rmid_busy_us, 31000);
    InterlockedExchange64(&rmid_window_mean_us, 35500);
    stats.issued = 145;
    rmid_after_join();
    assert(rmid_skip_behind == 1 && !strcmp(rmid_skip, "behind") && !test_rmid_slot10_calls);
    rf_focused = saved_focused;
    InterlockedExchange64(&rmid_busy_us, 0);
    InterlockedExchange64(&rmid_busy_mean_us, 0);
    InterlockedExchange64(&rmid_window_mean_us, 0);
    rmid_estimate = 0;
    stats.issued = 45;
    rmid_step_start = rf_qpc() - rf_freq() / 40;
    rmid_after_join();
    assert(rmid_skip_late == 1); /* 25 ms into the step */
    /* The main thread parks in the main loop's wait. */
    HANDLE main = CreateThread(NULL, 0, test_rmid_main, sem, 0, NULL);
    assert(main);
    for (unsigned i = 0; i < 2000 && InterlockedCompareExchange(&rmid_state, 0, 0) != RMID_PARKED; i++) {
        Sleep(1);
    }
    assert(InterlockedCompareExchange(&rmid_state, 0, 0) == RMID_PARKED);
    /* The step after its pathing join: the frame drawn as step 45's, the lists taken, the MoveWorker goes on. */
    stats.issued = 46;
    rmid_step_start = rf_qpc();
    rmid_after_join();
    assert(test_rmid_slot10_calls == 1 && test_rmid_issued_seen == 45 && test_rmid_open_seen == 1 &&
           test_rmid_rf_seen == 1 && stats.issued == 46);
    assert(!rmid_open && !rf_frame_open && rmid_frames == 1 && rmid_flips == 1 && test_rmid_flushes == 1 &&
           test_rmid_resets == 1 && test_rmid_destroys == 0);
    assert(test_rmid_reset_arg == X4P(RMID_LISTS) && *(int32_t *)(X4P(RMID_LIST_INDEX)) == 1 &&
           !*(uint32_t *)(test_rmid_frame + RMID_FRAME_FLAG));
    for (unsigned i = 0; i < RMID_SCRATCH_BYTES; i++) {
        assert(!X4P(RMID_SCRATCH + i)[0]);
    }
    assert(fabs(rmid_s - 0.5) < 0.05 && rmid_mw_us > 0 && !strcmp(rmid_stage, "running"));
    /* The step ends before the draw is due: g_semSimDone goes to the main loop at once (no sleep with the step's report
     * unsent); the picture stays flipped and the gate's waits draw it at its due time, on the main thread only. */
    assert(ReleaseSemaphore(sem, 1, NULL));
    assert(WaitForSingleObject(main, 5000) == WAIT_OBJECT_0 && test_rmid_main_result == 0 &&
           rmid_early_done == 1);
    if (rmid_deferred) { /* (on a slow test machine the due time may have passed: then the wait drew it itself) */
        assert(!rmid_draws && rmid_draw_pending &&
               InterlockedCompareExchange(&rmid_state, 0, 0) == RMID_DRAWING);
        const DWORD saved_main = main_thread;
        main_thread = GetCurrentThreadId() + 1;
        rmid_draw_due(1);
        assert(rmid_deferred && !rmid_draws); /* another thread: nothing */
        main_thread = GetCurrentThreadId();
        while (rf_qpc() < rmid_due) {
            Sleep(1);
        }
        rmid_draw_due(0);
        assert(!rmid_deferred && !rmid_draw_pending && rmid_deferred_draws == 1 && !rmid_deferred_forced);
        rmid_draw_due(1);
        assert(rmid_deferred_draws == 1); /* once */
        main_thread = saved_main;
    }
    { /* before a FrameTick the picture is drawn whatever the time (counted) */
        const DWORD saved_main = main_thread;
        const int64_t saved_due = rmid_due;
        const uint64_t draws = rmid_draws;
        const LONG state = InterlockedCompareExchange(&rmid_state, 0, 0);
        main_thread = GetCurrentThreadId();
        rmid_deferred = 1;
        rmid_due = rf_qpc() + rf_freq();
        InterlockedExchange(&rmid_state, RMID_DRAWING);
        rmid_draw_due(0);
        assert(rmid_deferred && rmid_draws == draws);
        rmid_draw_due(1);
        assert(!rmid_deferred && rmid_draws == draws + 1 && rmid_deferred_forced == 1 &&
               InterlockedCompareExchange(&rmid_state, 0, 0) == RMID_IDLE);
        /* the counts of the one real picture back for the checks below */
        rmid_draws = draws;
        rmid_due = saved_due;
        main_thread = saved_main;
        InterlockedExchange(&rmid_state, state);
        --test_rmid_begins;
        --test_rmid_draws_seen;
        --test_rmid_presents_seen;
        --rmid_presents[RMID_PRESENT_MID];
        --*(uint32_t *)(test_rmid_frame + RMID_FRAME_COUNT);
    }
    assert(test_rmid_begins == 1 && test_rmid_draws_seen == 1 && test_rmid_presents_seen == 1 &&
           rmid_draws == 1 && rmid_early_done == 1);
    assert(test_rmid_present_at >= rmid_due && rmid_presents[RMID_PRESENT_MID] == 1 &&
           *(uint32_t *)(test_rmid_frame + RMID_FRAME_COUNT) == 1);
    assert(InterlockedCompareExchange(&rmid_state, 0, 0) == RMID_IDLE && rmid_wait_ready == 1 &&
           rmid_wait_done == 1);
    CloseHandle(main);
    /* Stopped: the wait is X4's own again (a signalled semaphore returns at once). */
    main_thread = GetCurrentThreadId();
    InterlockedExchange(&rmid_active, 0);
    assert(ReleaseSemaphore(sem, 1, NULL) && rmid_wait(sem, 16) == WAIT_OBJECT_0 && !rmid_wait_foreign);
    /* A foreign handle passes through. */
    HANDLE other = CreateEventW(NULL, TRUE, TRUE, NULL);
    assert(rmid_wait(other, 0) == WAIT_OBJECT_0 && rmid_wait_foreign == 1);
    CloseHandle(other);
    char out[2048];
    assert(rmid_status(out, sizeof(out)) && strstr(out, "frames=1") && strstr(out, "busy:1") &&
           strstr(out, "budget_skips=1 behind_skips=1"));
    test_rmid_engine_done();
    CloseHandle(sem);
    ui_thread = saved_ui;
    main_thread = saved_main;
    gate_tick_hz = saved_hz;
    rf_fps = saved_fps;
    boot_phase = saved_phase;
    stats.issued = saved_issued;
    stats.active = saved_active;
    rf_interval = saved_interval;
    rf_ready_flag = saved_ready;
    test_rmid_reset_state();
}
/* Streamline on: the midstep's draw takes a new frame token as FrameTick's start does; its Reflex / DLSS-G paths: none. */
static unsigned test_rmid_token_calls, test_rmid_token_virtual;
static void *test_rmid_token_vtable[1], *test_rmid_token_object[1];
static void test_rmid_token_first(void *self) {
    assert(self == test_rmid_token_object);
    ++test_rmid_token_virtual;
}
static int test_rmid_new_token(void *at, const void *index) {
    assert(!index);
    ++test_rmid_token_calls;
    *(void **)at = test_rmid_token_object;
    return test_rmid_token_calls == 2 ? 1 : 0; /* the second fails */
}
static void test_rmid_streamline(void) {
    static __declspec(align(16)) unsigned char helper[0x40], state[0x1100];
    memset(state, 0, sizeof(state));
    *(unsigned char **)(helper + 0x30) = state;
    *(void **)(X4P(RMID_STREAMLINE)) = helper;
    *(void **)(X4P(RMID_FRAMEGEN)) = NULL;
    *(void **)(X4P(RMID_SL_NEW_TOKEN)) = (void *)test_rmid_new_token;
    test_rmid_token_vtable[0] = (void *)test_rmid_token_first;
    test_rmid_token_object[0] = test_rmid_token_vtable;
    test_rmid_token_calls = test_rmid_token_virtual = 0;
    rmid_tokens = rmid_token_errors = 0;
    rmid_frame_token();
    assert(!test_rmid_token_calls && !rmid_tokens); /* off: nothing */
    state[0] = 1;
    assert(!rmid_streamline_on());
    rmid_frame_token();
    assert(test_rmid_token_calls == 1 && test_rmid_token_virtual == 1 && state[RMID_SL_FRAME] == 1 &&
           rmid_tokens == 1);
    state[RMID_SL_FRAME] = 0;
    rmid_frame_token();
    assert(rmid_token_errors == 1 && state[RMID_SL_FRAME] == 1 && rmid_tokens == 2); /* logged, on */
    state[3] = 1;
    assert(!rmid_streamline_on());
    state[4] = 1;
    assert(rmid_streamline_on());
    char out[2048];
    assert(rmid_status(out, sizeof(out)) && strstr(out, "sl=1110 tokens=2 token_errors=1"));
    state[0] = state[3] = state[4] = 0;
    assert(!rmid_streamline_on());
    static unsigned char fg[0x25e720];
    fg[RMID_FRAMEGEN_ON] = 1;
    *(void **)(X4P(RMID_FRAMEGEN)) = fg;
    assert(rmid_streamline_on());
    *(void **)(X4P(RMID_FRAMEGEN)) = NULL;
    *(void **)(X4P(RMID_STREAMLINE)) = NULL;
    *(void **)(X4P(RMID_SL_NEW_TOKEN)) = NULL;
    memset(rmid_sl_bytes, 0, sizeof(rmid_sl_bytes));
    rmid_tokens = rmid_token_errors = 0;
}
static void test_render_midstep(void) {
    test_rmid_streamline();
    test_rmid_config();
    test_rmid_plan();
    test_rmid_adaptive();
    test_rmid_presents();
    test_rmid_site();
    test_rmid_handshake();
    puts("render midstep: plan, adaptive budget, presents, wait site, two-thread handshake (fake engine memory, stand-in X4 functions)");
}
static void test_render_midstep_native_image(const char *path) {
    unsigned char *prior = image;
    int saved = rmid_pins_checked;
    image = test_pmath_map(path);
    rmid_pins_checked = 0;
    assert(rmid_pins());
    int32_t d;
    /* The main loop: frameInFlight, g_semSimDone, the 16 ms wait through the import slot, the timeout test. */
    memcpy(&d, X4P(0x12ae882), 4);
    assert(X4REL(0x12ae887u, d) == 0x31c20ccu);
    memcpy(&d, X4P(0x12ae891), 4);
    assert(X4REL(0x12ae895u, d) == RMID_SEM_DONE && *(uint32_t *)(X4P(0x12ae88a)) == 16);
    assert(X4P(RMID_WAIT_SITE)[0] == 0xff && X4P(RMID_WAIT_SITE + 1)[0] == 0x15);
    memcpy(&d, X4P(RMID_WAIT_SITE) + 2, 4);
    assert(X4REL(RMID_WAIT_SITE + 6u, d) == RMID_WAIT_IAT);
    assert(*(uint32_t *)(X4P(0x12ae8a9)) == 0x102);
    /* FrameTick's part 3 and part 6, the calls the module replays and their data. */
    static const struct {
        unsigned at, target;
    } calls[] = {{0xfa33b3u, RMID_FLUSH},  {0xfa33d0u, RMID_RESET}, {0xfa33eau, RMID_DESTROY},
                 {0xfa344fu, RMID_BEGIN},  {0xfa3459u, RMID_DRAW},  {0xfa3467u, RMID_PRESENT},
                 {0xef4673u, RMID_PREPASS}};
    for (unsigned i = 0; i < sizeof(calls) / sizeof(*calls); i++) {
        assert(X4P(calls[i].at)[0] == 0xe8);
        memcpy(&d, X4P(calls[i].at) + 1, 4);
        assert(X4REL(calls[i].at + 5u, d) == calls[i].target);
    }
    memcpy(&d, X4P(0xfa3393), 4);
    assert(X4REL(0xfa3397u, d) == RMID_FRAME && *(uint32_t *)(X4P(0xfa339a)) == RMID_FRAME_FLAG);
    assert(*(uint32_t *)(X4P(0xfa33a0)) == RMID_FRAME_RENDER &&
           *(uint32_t *)(X4P(0xfa33ad)) == RMID_GFX_PENDING);
    memcpy(&d, X4P(0xfa33a9), 4);
    assert(X4REL(0xfa33b1u, d) == RMID_GFX_FLAGS);
    memcpy(&d, X4P(0xfa33bb), 4);
    assert(X4REL(0xfa33bfu, d) == RMID_LIST_INDEX && *(uint32_t *)(X4P(0xfa33c2)) == RMID_LISTS_STRIDE);
    memcpy(&d, X4P(0xfa33c9), 4);
    assert(X4REL(0xfa33cdu, d) == RMID_LISTS);
    memcpy(&d, X4P(0xfa33df), 4);
    assert(X4REL(0xfa33e3u, d) == RMID_VIDEO && *(uint32_t *)(X4P(0xfa33e6)) == RMID_VIDEO_QUEUE);
    memcpy(&d, X4P(0xfa343f), 4);
    assert(X4REL(0xfa3444u, d) == RMID_MOVEWORKER);
    /* The MoveWorker frame after its pathing kick: the game time sync, the scratch, the cameras. */
    memcpy(&d, X4P(0xef461b), 4);
    assert(X4REL(0xef461fu, d) == 0x14b8e20u);
    memcpy(&d, X4P(0xef4625), 4);
    assert(X4REL(0xef4629u, d) == RMID_SCRATCH);
    memcpy(&d, X4P(0xef4648), 4);
    assert(X4REL(0xef464cu, d) == RMID_UNIVERSE);
    assert(*(uint32_t *)(X4P(0xef4654)) == RMID_CAMERAS &&
           *(uint32_t *)(X4P(0xef465b)) == RMID_CAMERA_COUNT && X4P(0xef4662)[0] == 0x58);
    /* FrameTick's start: Streamline's state, the new token at +0x38, the frame byte, then the Reflex / DLSS-G test (4, 3). */
    memcpy(&d, X4P(0xfa2d9e), 4);
    assert(X4REL(0xfa2da2u, d) == RMID_STREAMLINE && X4P(0xfa2da5)[0] == 0x30);
    assert(X4P(0xfa2dae)[0] == RMID_SL_TOKEN);
    memcpy(&d, X4P(0xfa2db3), 4);
    assert(X4REL(0xfa2db7u, d) == RMID_SL_NEW_TOKEN);
    assert(*(uint32_t *)(X4P(0xfa2de4)) == RMID_SL_FRAME && X4P(0xfa2de8)[0] == 1);
    assert(X4P(0xfa2dfb)[0] == 4 && X4P(0xfa2e01)[0] == 3);
    X4P(0x12ae896)[0] ^= 1;
    rmid_pins_checked = 0;
    assert(!rmid_pins());
    X4P(0x12ae896)[0] ^= 1;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    rmid_pins_checked = saved;
    puts("render midstep on X4.exe: the main loop's wait, FrameTick's flip and draw calls, the MoveWorker's camera pre-pass pinned");
}
