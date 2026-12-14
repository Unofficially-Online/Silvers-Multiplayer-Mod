/* Render midstep, part: the MoveWorker side after the pathing join, with the due time and slot 10's
 * replay. */

/* ---- MoveWorker side (path_release, after the pathing join) ---- */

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
