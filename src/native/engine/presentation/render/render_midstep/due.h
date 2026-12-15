/* Render midstep, part: the MoveWorker's due time for the midstep picture and the skip note. */

static int rmid_skip_why(const char *why, uint64_t *counter) {
    rmid_skip = why;
    ++*counter;
    return 0;
}
/* Hold only a full half-step picture. A short gap already has a nearer deadline. */
static int64_t rmid_walk_due(int64_t due, int64_t offset, int64_t half, int64_t next, int64_t interval) {
    wsm_clear_shift();
    if (wsm_armed && wsm_mode != WSM_OFF && offset == half) {
        const int64_t seen = wsm_seen(), lag = wsm_lag(1);
        const int64_t start = seen >= rmid_step_start ? seen : rmid_step_start + lag;
        const int64_t cap =
                rf_refresh >= RF_REFRESH_MIN ? rf_freq() / (2 * (int64_t)rf_refresh) : interval / 2;
        int64_t shift = 0;
        const int64_t held = wsm_mid_due(due, start, half, wsm_lag(0), cap, &shift);
        if (wsm_plan(shift, held > next - interval / 2)) {
            due = held;
        }
    }
    return due;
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
    due = rmid_walk_due(due, offset, half, next, interval);
    rmid_due = due;
    double s = (double)(due - anchor) /
               (double)rdisp_unit(
                       step); /* render_display.h: the tick, or the steps' period below the tick rate */
    rmid_s = s < 0 ? 0 : s > 1 ? 1 : s;
    rmid_present = due;
    return 1;
}
