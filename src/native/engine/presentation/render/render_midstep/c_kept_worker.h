/* Render midstep, part: the MoveWorker side after the pathing join, with the due time and slot 10's
 * replay. */

/* ---- MoveWorker side (path_release, after the pathing join) ---- */

static int rmid_skip_why(const char *why, uint64_t *counter) {
    rmid_skip = why;
    ++*counter;
    return 0;
}
static int rmid_due_plan(int64_t now) {
    const int64_t step = gate_tick_hz ? rf_freq() / (int64_t)gate_tick_hz : 0,
                  interval = rf_interval > 0 ? rf_interval : step / 2;
    if (step <= 0 || !rmid_step_start) {
        return 0;
    }
    /* Half way to the next step's picture: the steps' measured period when it is longer than the tick, never
     * less than one frame interval after the step's. */
    const int64_t own = InterlockedCompareExchange64(&rmid_period_cur, 0,
                                                     0); /* this step's phase of the pass stride, when kept */
    const int64_t period = own > 0 ? own : InterlockedCompareExchange64(&rmid_period, 0, 0),
                  half = period > step ? period / 2 : step / 2;
    int64_t offset = half, next = rmid_step_start + (period > step ? period : step), anchor = rmid_step_start;
    if (rf_pacing != RF_PACING_CLASSIC) {
        /* 'even': when a render-only frame fits after this step's work, the hole to fill is that work alone:
         * its middle. The anchor is the previous gap's first render-only frame (rf_gap_first), else this
         * step's FrameTick: one anchor for every extra frame of a step, so the drawn time never runs back. */
        const int64_t busy =
                (int64_t)InterlockedCompareExchange64(&rmid_busy_mean_us, 0, 0) * rf_freq() / 1000000;
        const int64_t margin = (int64_t)RF_MARGIN_US * rf_freq() / 1000000;
        if (busy > 0 && rf_estimate > 0 &&
            busy + (rmid_estimate > 0 ? rmid_estimate : 0) + rf_estimate + margin <=
                    (period > step ? period : step)) {
            offset = busy / 2;
            next = rmid_step_start + busy;
            ++rmid_due_gap;
        }
        if (rf_last_gap && rf_gap_first > 0 && rf_gap_first < rmid_step_start &&
            rmid_step_start - rf_gap_first < 2 * rdisp_unit(step)) {
            anchor = rf_gap_first;
            ++rmid_anchor_gap;
        }
    }
    int64_t due = rmid_step_start + (offset > interval ? offset : interval),
            ready = now + (rmid_estimate ? rmid_estimate : rf_freq() / 500);
    if (due < ready) {
        due = ready;
    }
    if (due > next - interval / 2) {
        return 0; /* too close to the next picture */
    }
    rmid_due = due;
    double s = (double)(due - anchor) /
               (double)rdisp_unit(
                       step); /* render_display.h: the tick, or the steps' period below the tick rate */
    rmid_s = s < 0 ? 0 : s > 1 ? 1 : s;
    rmid_present = due;
    return 1;
}
static void rmid_render_slot10(void) {
    unsigned char *table = *(unsigned char **)(X4P(TABLE_RVA));
    void *slot = table ? ((void **)table)[RF_RENDER_SLOT] : NULL;
    if (!slot) {
        return;
    }
    memset(X4P(RMID_SCRATCH), 0, RMID_SCRATCH_BYTES);
    unsigned char *universe = *(unsigned char **)(X4P(RMID_UNIVERSE));
    rmid_cameras = 0;
    if (universe) {
        uint64_t count = *(uint64_t *)(universe + RMID_CAMERA_COUNT);
        unsigned char **at = (unsigned char **)(universe + RMID_CAMERAS),
                      **end = (unsigned char **)(universe + (count + 0x58) * 8);
        for (; at < end && rmid_cameras < RMID_CAMERAS_MAX; ++at, ++rmid_cameras) {
            rmid_fn.prepass(*at);
        }
    }
    rmid_ptr_fn move = (rmid_ptr_fn)(*(void ***)slot)[1];
    move(slot);
}
/* Called at the end of path_release (MoveWorker) for every admitted step with serial pathing. */
static void rmid_after_join(void) {
    if (!InterlockedCompareExchange(&rmid_active, 0, 0) || GetCurrentThreadId() != ui_thread ||
        !stats.active) {
        return;
    }
    if (rmid_tick == stats.issued) {
        rmid_skip = "once";
        return;
    }
    rmid_tick = stats.issued;
    ++rmid_steps;
    if (!InterlockedCompareExchange(&rf_ready_flag, 0, 0) || boot_phase != 3) {
        rmid_skip_why("ready", &rmid_skip_ready);
        return;
    }
    if (join_catching_up()) {
        rmid_skip_why("join", &rmid_skip_join);
        return;
    }
    if (rmid_streamline_on()) {
        rmid_skip_why("streamline", &rmid_skip_streamline);
        return;
    }
    if (rmid_throttled()) {
        rmid_skip_why("throttle", &rmid_skip_throttle);
        return;
    }
    if (!rmid_gfx_ok(rmid_frame_object())) {
        rmid_skip_why("gfx", &rmid_skip_gfx);
        return;
    }
    { /* adaptive: unless the game is clearly behind or the last step was a stall */
        const char *why = "-";
        const uint64_t tick_us = gate_tick_hz ? 1000000u / gate_tick_hz : 0,
                       busy = (uint64_t)InterlockedCompareExchange64(&rmid_busy_us, 0, 0);
        rmid_predict_us = busy ? busy + (rmid_estimate > 0 ? rf_us(rmid_estimate) : 0) + RMID_MARGIN_US
                               : 0; /* the room it would need (the row) */
        const uint64_t busy_mean = (uint64_t)InterlockedCompareExchange64(&rmid_busy_mean_us, 0, 0);
        if (!rmid_fits_paced(rf_pacing == RF_PACING_CLASSIC || busy > busy_mean ? busy : busy_mean, tick_us,
                             (uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us, 0, 0),
                             rmid_estimate > 0 ? rf_us(rmid_estimate) : 0,
                             rmid_pacing_for(rf_pacing, (int)rf_focused), &why)) {
            rmid_skip_why(why, !strcmp(why, "behind") ? &rmid_skip_behind : &rmid_skip_budget);
            return;
        }
        if (!strcmp(why, "slack")) {
            ++rmid_slack_frames;
        } else if (!strcmp(why, "frames")) {
            ++rmid_behind_frames;
        } else if (!strcmp(why, "front")) {
            ++rmid_front_frames;
        }
    }
    if (rf_pass_running()) {
        rmid_skip_why("pass", &rf_pass_live);
        return;
    } /* never beside a running pass (presentation/render/render_frames.h) */
    const int64_t begin = rf_qpc();
    if (!rmid_due_plan(begin)) {
        rmid_skip_why("late", &rmid_skip_late);
        return;
    }
    if (InterlockedCompareExchange(&rmid_state, RMID_RENDER, RMID_PARKED) != RMID_PARKED) {
        rmid_skip_why("main_busy", &rmid_skip_busy);
        return;
    }
    /* The main thread is parked in rmid_wait and stays there until FLIPPED: only this thread runs gate code.
     */
    int64_t slot_begin = 0, slot_end = 0;
    __try {
        --stats.issued;
        InterlockedExchange(&rf_frame_open, 1);
        InterlockedExchange(&rmid_open, 1);
        slot_begin = rf_qpc();
        rmid_render_slot10();
        slot_end = rf_qpc();
    } __finally {
        InterlockedExchange(&rmid_open, 0);
        InterlockedExchange(&rf_frame_open, 0);
        ++stats.issued;
        ResetEvent(rmid_flipped_event);
        InterlockedExchange(&rmid_state, RMID_READY);
        SetEvent(rmid_ready_event);
    }
    const int64_t parked = rf_qpc();
    DWORD waited = WaitForSingleObject(rmid_flipped_event, RMID_FLIP_MS);
    const int64_t end = rf_qpc();
    if (waited != WAIT_OBJECT_0) {
        rmid_fail("flip_timeout");
        finish(RMID_STOP_REASON);
        return;
    }
    ++rmid_frames;
    rmid_s_last = rmid_s;
    rmid_s_sum += rmid_s;
    rmid_slot10_us = rf_us(slot_end - slot_begin);
    rmid_slot10_sum_us += rmid_slot10_us;
    rmid_park_us = rf_us(end - parked);
    rmid_park_sum_us += rmid_park_us;
    if (rmid_park_us > rmid_park_max_us) {
        rmid_park_max_us = rmid_park_us;
    }
    rmid_mw_us = rf_us(end - begin);
    rmid_mw_sum_us += rmid_mw_us;
    if (rmid_mw_us > rmid_mw_max_us) {
        rmid_mw_max_us = rmid_mw_us;
    }
    InterlockedExchange64(&rmid_step_mid_us,
                          (LONG64)rmid_mw_us); /* the step's busy note leaves it out (rmid_busy_note) */
    rmid_estimate = rmid_estimate ? (7 * rmid_estimate + (end - begin)) / 8 : (end - begin);
    rmid_skip = "-";
    rmid_stage = "running";
}
