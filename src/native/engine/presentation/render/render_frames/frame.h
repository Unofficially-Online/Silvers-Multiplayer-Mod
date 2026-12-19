/* Render frames, part: the MoveWorker side, one render-only frame (main thread) and its checks. */

/* ---- MoveWorker side (forward-declared for path_release, mt_wait and the render wrapper) ---- */

/* The pathing kick of a render-only frame: no pass, no join, none of the per-step work. */
/* X4's pathing manager (g_PathingManager), NULL before it exists. */
static unsigned char *rf_manager(void) {
    unsigned char *manager = NULL;
    memcpy(&manager, X4P(0x6cf21c8), sizeof(manager));
    return manager;
}
static BOOL rf_path_release(HANDLE semaphore, LONG count, LPLONG previous) {
    unsigned char *manager = rf_manager();
    if (GetCurrentThreadId() != ui_thread || !manager || count != 1 || previous ||
        semaphore != *(HANDLE *)(manager + 0x18)) {
        rf_fail("pathing_kick");
        finish(RF_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    rf_mw_started = rf_qpc();
    ++rf_mw_frames;
    return TRUE;
}
/* X4's pathing manager while it says 'released', not joined (a render-only frame's kick released no pass:
 * at X4's quit, once the world's teardown has begun, nothing else can be in flight); else NULL. */
static unsigned char *rf_owed_manager(void) {
    unsigned char *manager = rf_manager();
    int state = 0;
    unsigned char waited = 1;
    if (!manager || !x4_pathing_manager_read_worker_thread_state_at(manager, &state, sizeof(state)) ||
        !x4_pathing_manager_read_waited_at(manager, &waited, sizeof(waited))) {
        return NULL;
    }
    return !waited && state >= 1 && state <= 2 ? manager : NULL;
}
/* 1 while X4's pathing manager waits for a pass it was told was released (read only). */
static int rf_quit_owed(void) {
    return rf_owed_manager() != NULL;
}
/* X4's quit (main thread, mass traffic's shutdown wait, the teardown under way): a render-only frame's kick
 * released no pass, so the MoveWorker's world teardown would wait for its join for ever (WaitAndSwapBuffers:
 * 'released', not joined). Its done token is given once, as the pass would have. */
static int rf_quit_pay(void) {
    unsigned char *manager = rf_owed_manager();
    HANDLE done = NULL;
    if (!manager || !x4_pathing_manager_read_done_semaphore_at(manager, &done, sizeof(done)) || !done) {
        return RF_QUIT_UNOWED;
    }
    LONG prior = 0;
    return ReleaseSemaphore(done, 1, &prior) ? RF_QUIT_PAID : RF_QUIT_PAY_FAILED;
}
/* The MoveWorker back in its frame-start wait (mt_wait): the render-only frame's own time. */
static void rf_worker_end(void) {
    if (!rf_mw_started) {
        return;
    }
    rf_mw_us = rf_us(rf_qpc() - rf_mw_started);
    rf_mw_started = 0;
}
/* Slot 10's duration (render RNG wrapper): in a render-only frame, or in the step's frame. */
static void rf_slot10_done(int64_t ticks) {
    uint64_t us = rf_us(ticks);
    if (InterlockedCompareExchange(&rf_frame_open, 0, 0)) {
        rf_slot10_r_us = us;
        ++rf_slot10_r_calls;
    } else {
        rf_slot10_step_us = us;
    }
}

/* ---- Main thread: one render-only frame ---- */

/* One render-only frame: masked table, held passes, dt 0 for this FrameTick only. */
static unsigned rf_render(tick_fn original, void *frame, unsigned char loading, int late, int64_t lateness) {
    if (!rf_gap) {
        rf_gap_frames = 0;
        if (!rf_mask_apply()) {
            rf_mask_restore();
            return RF_STOP_REASON;
        }
        rf_hold();
        rf_gap = 1;
        rf_stage = "gap";
    }
    if (!rf_dt_zero_set()) {
        return RF_STOP_REASON;
    }
    if (late) {
        ++rf_late;
        uint64_t us = rf_us(lateness);
        if (us > rf_late_us_max) {
            rf_late_us_max = us;
        }
    }
    rf_frame_start = rf_last_start = rf_qpc();
    if (!rf_gap_frames) {
        rf_gap_first = rf_frame_start; /* the step's picture is presented by this FrameTick */
    }
    InterlockedExchange(&rf_frame_open, 1);
    gate_original_once(original, frame, loading);
    rmid_present_mark(RMID_PRESENT_RENDER);
    int64_t done = rf_qpc();
    rf_main_us = rf_us(done - rf_frame_start);
    rf_main_sum_us += rf_main_us;
    if (!rf_dt_back()) {
        return RF_STOP_REASON;
    }
    ++rf_frames;
    ++rf_gap_frames;
    return RF_STARTED;
}
/* The frame just run was render-only: account it and check that nothing moved. */
static int rf_after_frame(void) {
    InterlockedExchange(&rf_frame_open, 0);
    int64_t now = rf_qpc(), period = now - rf_frame_start;
    rf_period_us = rf_us(period);
    rf_period_sum_us += rf_period_us;
    if (rf_period_us > rf_period_max_us) {
        rf_period_max_us = rf_period_us;
    }
    /* A frame that hung (a load, another window) counts as three of the usual ones, so one long frame cannot
     * push the estimate past every gap for good. */
    rf_estimate = rf_estimate ? (7 * rf_estimate + (period > 3 * rf_estimate ? 3 * rf_estimate : period)) / 8
                              : period;
    uint64_t game, real, unpaused;
    memcpy(&game, X4P(GAME_RVA), 8);
    memcpy(&real, X4P(REAL_RVA), 8);
    memcpy(&unpaused, X4P(RF_UNPAUSED), 8);
    if (game != rf_game_bits || real != rf_real_bits || unpaused != rf_unpaused_bits) {
        return rf_fail("time_moved");
    }
    if (*(uint64_t *)(X4P(RF_DT_WORD)) != fixed_dt_bits) {
        return rf_fail("dt_word");
    }
    if (!rf_mask_intact()) {
        return rf_fail("table_changed");
    }
    return 1;
}
/* The socket until 'at' (or the first datagram), without busy waiting longer than a spin. */
static void rf_poll(int64_t at) {
    int64_t left = at - rf_qpc();
    if (left <= 0) {
        return;
    }
    uint64_t us = rf_us(left);
    if (us <= GATE_PACE_SPIN_US) {
        YieldProcessor();
        return;
    }
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(connection, &readable);
    struct timeval tv;
    us -= GATE_PACE_SPIN_US / 2;
    tv.tv_sec = (long)(us / 1000000);
    tv.tv_usec = (long)(us % 1000000);
    select(0, &readable, NULL, NULL, &tv);
}
static int lookahead_held(uint64_t tick) {
    const lookahead_permit *e = &lookahead_permits[tick % LOOKAHEAD_RING];
    return e->used && e->tick == tick;
}
