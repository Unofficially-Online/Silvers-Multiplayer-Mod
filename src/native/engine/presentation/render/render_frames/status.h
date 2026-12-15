/* Render frames, part: the RENDER_FRAMES row and the frame split. */

/* ---- Status and the frame split ---- */

static int rf_status(char *out, size_t capacity) {
    uint64_t total = rf_steps + rf_frames;
    status_row row = status_begin(out, capacity);
    status_uint(&row, "fps", rf_fps);
    status_uint(&row, "eff_fps", rf_eff_fps);
    status_uint(&row, "x4_limit", rf_x4_limit);
    status_text(&row, "pacing",
                rf_pacing == RF_PACING_CLASSIC  ? "classic"
                : rf_pacing == RF_PACING_FRAMES ? "frames"
                : rf_pacing == RF_PACING_FRONT  ? "front"
                                                : "even");
    status_uint(&row, "refresh", rf_refresh);
    status_uint(&row, "focused", rf_focused);
    status_uint(&row, "background", rf_background_fps);
    status_int(&row, "ready", strcmp(rf_missing, "-") == 0);
    status_text(&row, "missing", rf_missing);
    status_text(&row, "stage", rf_stage);
    status_text(&row, "why", rf_why);
    status_u64(&row, "steps", rf_steps);
    status_u64(&row, "rframes", rf_frames);
    status_u64(&row, "per_step_x100", rf_steps ? total * 100 / rf_steps : 0);
    status_key(&row, "hist");
    status_append_u64(&row, rf_hist[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, rf_hist[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, rf_hist[2]);
    status_append_text(&row, "/");
    status_append_u64(&row, rf_hist[3]);
    status_append_text(&row, "/");
    status_append_u64(&row, rf_hist[4]);
    status_u64(&row, "last_gap", rf_last_gap);
    status_u64(&row, "max_gap", rf_max_gap);
    status_u64(&row, "period_us", rf_period_us);
    status_u64(&row, "mean_period_us", rf_frames ? rf_period_sum_us / rf_frames : 0);
    status_u64(&row, "max_period_us", rf_period_max_us);
    status_u64(&row, "main_us", rf_main_us);
    status_u64(&row, "mw_us", rf_mw_us);
    status_u64(&row, "mw_frames", rf_mw_frames);
    status_u64(&row, "slot10_r_us", rf_slot10_r_us);
    status_u64(&row, "slot10_step_us", rf_slot10_step_us);
    status_u64(&row, "est_us", rf_us(rf_estimate));
    status_u64(&row, "interval_us", rf_us(rf_interval));
    status_u64(&row, "late", rf_late);
    status_u64(&row, "late_us_max", rf_late_us_max);
    status_u64(&row, "not_ready", rf_not_ready);
    status_u64(&row, "holds", rf_holds);
    status_uint(&row, "masked", rf_masked_count);
    status_i64(&row, "failures", rf_failures);
    status_int(&row, "restored", rf_restored);
    status_u64(&row, "pass_live", rf_pass_live);
    status_key(&row, "tls");
    status_append_u64(&row, rf_tls_steps);
    status_append_text(&row, "/");
    status_append_u64(&row, rf_tls_fixed);
    return status_end(&row);
}
/* The split of the last step's MoveWorker frame (sim_us): slot 10 and the rest, plus the render-only frames
 * of the gap before the current step. Needs the render RNG wrapper for slot10_us. */
static int rf_split(char *out, size_t capacity) {
    long long rest = (long long)gate_sim_us - (long long)rf_slot10_step_us;
    status_row row = status_begin(out, capacity);
    status_u64(&row, "slot10_us", rf_slot10_step_us);
    status_i64(&row, "sim_rest_us", rest);
    status_u64(&row, "rframes", rf_last_gap);
    status_u64(&row, "rframe_us", rf_period_us);
    return status_end(&row);
}
