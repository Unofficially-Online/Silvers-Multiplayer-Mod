/* Render midstep, part: the RENDER_MIDSTEP row. */

/* rmid_status's fields draws= to s_last_x1000= */
static void rmid_status_draws(status_row *row) {
    status_u64(row, "draws", rmid_draws);
    status_u64(row, "flips", rmid_flips);
    status_u64(row, "cancels", rmid_cancels);
    status_key(row, "skips");
    status_append_text(row, "ready:");
    status_append_u64(row, rmid_skip_ready);
    status_append_text(row, "/join:");
    status_append_u64(row, rmid_skip_join);
    status_append_text(row, "/busy:");
    status_append_u64(row, rmid_skip_busy);
    status_append_text(row, "/streamline:");
    status_append_u64(row, rmid_skip_streamline);
    status_append_text(row, "/throttle:");
    status_append_u64(row, rmid_skip_throttle);
    status_append_text(row, "/gfx:");
    status_append_u64(row, rmid_skip_gfx);
    status_append_text(row, "/late:");
    status_append_u64(row, rmid_skip_late);
    status_i64(row, "s_last_x1000", rmid_s_last * 1000.0);
}
/* rmid_status's fields park_max_us= to busy_notes= */
static void rmid_status_park_max_us(status_row *row) {
    status_u64(row, "park_max_us", rmid_park_max_us);
    status_u64(row, "flip_us", rmid_flip_us);
    status_u64(row, "flip_mean_us", rmid_flips ? rmid_flip_sum_us / rmid_flips : 0);
    status_u64(row, "draw_us", rmid_draw_us);
    status_u64(row, "draw_mean_us", rmid_draws ? rmid_draw_sum_us / rmid_draws : 0);
    status_u64(row, "draw_late", rmid_draw_late);
    status_u64(row, "draw_late_max_us", rmid_draw_late_us_max);
    status_u64(row, "early_done", rmid_early_done);
    status_uint(row, "cameras", rmid_cameras);
    status_u64(row, "waits", rmid_waits);
    status_u64(row, "ready", rmid_wait_ready);
    status_u64(row, "done", rmid_wait_done);
    status_u64(row, "timeouts", rmid_wait_timeout);
    status_u64(row, "foreign", rmid_wait_foreign);
    status_key(row, "sl");
    status_append_uint(row, rmid_sl_bytes[0] != 0);
    status_append_uint(row, rmid_sl_bytes[1] != 0);
    status_append_uint(row, rmid_sl_bytes[2] != 0);
    status_append_uint(row, rmid_sl_bytes[3] != 0);
    status_u64(row, "tokens", rmid_tokens);
    status_u64(row, "token_errors", rmid_token_errors);
    status_int(row, "failures", rmid_failures);
    status_int(row, "restored", rmid_restored);
    status_u64(row, "budget_skips", rmid_skip_budget);
    status_u64(row, "behind_skips", rmid_skip_behind);
    status_u64(row, "busy_us", InterlockedCompareExchange64(&rmid_busy_us, 0, 0));
    status_u64(row, "busy_mean_us", InterlockedCompareExchange64(&rmid_busy_mean_us, 0, 0));
    status_u64(row, "predict_us", rmid_predict_us);
    status_u64(row, "busy_notes", rmid_busy_notes);
}
/* ---- Status ---- */

static int rmid_status(char *out, size_t capacity) {
    const uint64_t frames = rmid_frames ? rmid_frames : 1;
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", rmid_armed);
    status_int(&row, "installed", rmid_installed);
    status_text(&row, "stage", rmid_stage);
    status_text(&row, "why", rmid_why);
    status_text(&row, "skip", rmid_skip);
    status_u64(&row, "steps", rmid_steps);
    status_u64(&row, "frames", rmid_frames);
    rmid_status_draws(&row);
    status_i64(&row, "s_mean_x1000", rmid_s_sum * 1000.0 / (double)frames);
    status_u64(&row, "mw_us", rmid_mw_us);
    status_u64(&row, "mw_mean_us", rmid_mw_sum_us / frames);
    status_u64(&row, "mw_max_us", rmid_mw_max_us);
    status_u64(&row, "slot10_us", rmid_slot10_us);
    status_u64(&row, "slot10_mean_us", rmid_slot10_sum_us / frames);
    status_u64(&row, "park_us", rmid_park_us);
    status_u64(&row, "park_mean_us", rmid_park_sum_us / frames);
    rmid_status_park_max_us(&row);
    status_u64(&row, "rate_x100",
               InterlockedCompareExchange64(&rmid_window_mean_us, 0, 0) > 0
                       ? 100000000ull / (uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us, 0, 0)
                       : 0);
    status_uint(&row, "window_n", rmid_window_n);
    status_u64(&row, "slack_frames", rmid_slack_frames);
    status_u64(&row, "behind_frames", rmid_behind_frames);
    status_u64(&row, "due_gap", rmid_due_gap);
    status_u64(&row, "anchor_gap", rmid_anchor_gap);
    status_u64(&row, "unit_us", (unsigned long long)rf_us(InterlockedCompareExchange64(&rmid_unit, 0, 0)));
    status_u64(&row, "front_frames", rmid_front_frames);
    status_key(&row, "deferred");
    status_append_u64(&row, rmid_deferred_draws);
    status_append_text(&row, "/");
    status_append_u64(&row, rmid_deferred_forced);
    status_uint(&row, "phases", rmid_phases());
    status_key(&row, "period_ph_us");
    status_append_u64(&row, rf_us(rmid_period_ph[0]));
    status_append_text(&row, "/");
    status_append_u64(&row, rf_us(rmid_period_ph[1]));
    (void)rmid_skip_off;
    return status_end(&row);
}
