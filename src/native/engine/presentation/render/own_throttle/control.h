/* Own throttle, part: arming, the stop and the status row. */

/* ---- Arming and status ---- */

/* Every count and the model from zero, at arming. */
static void othr_clear(void) {
    for (unsigned i = 0; i < OTHR_FITS; i++) {
        othr_fit_reset(&othr_fits[i], othr_fit_dims[i]);
    }
    memset(&othr_held, 0, sizeof(othr_held));
    othr_held_tick = 0;
    memset(&othr_prev, 0, sizeof(othr_prev));
    othr_prev_tick = 0;
    othr_prev_valid = 0;
    memset(othr_obs_ring, 0, sizeof(othr_obs_ring));
    memset(othr_levels, 0, sizeof(othr_levels));
    memset(othr_refused_at, 0, sizeof(othr_refused_at));
    memset(othr_refused_state, 0, sizeof(othr_refused_state));
    othr_grace = 6;
    othr_lag_max = 0;
    othr_dt = othr_last_now = 0;
    memset(othr_slope, 0, sizeof(othr_slope));
    memset(othr_slope_known, 0, sizeof(othr_slope_known));
    othr_smooth_err = 0;
    othr_motion_err = 0;
    othr_seen_tick = 0;
    othr_smooth_samples = othr_motion_samples = 0;
    memset(othr_order, 0, sizeof(othr_order));
    othr_hook_calls = othr_hook_short = othr_hook_thread = 0;
    memset(othr_motion_why, 0, sizeof(othr_motion_why));
    othr_calls = othr_adjusted = othr_outside = othr_stale = othr_frames = othr_partial = 0;
    memset(othr_abstains, 0, sizeof(othr_abstains));
    memset(othr_confirmed, 0, sizeof(othr_confirmed));
    memset(othr_refused, 0, sizeof(othr_refused));
    memset(othr_unseen, 0, sizeof(othr_unseen));
    othr_motion_paths = othr_motion_refused = othr_rows_written = 0;
    memset(&othr_last, 0, sizeof(othr_last));
    memset(&othr_resp, 0, sizeof(othr_resp));
    othr_resp_opened = othr_resp_led = 0;
}
/* rows: a row every N ticks while the screen shows something the simulation does not yet (0 none); motion:
 * own_predict's command path takes the predicted throttle. After gate.own_predict('present', ...); an
 * identical rerun succeeds. */
static int othr_arm(unsigned rows, int motion, const char **why) {
    *why = "-";
    if (othr_armed) {
        if (rows == othr_rows && (motion != 0) == othr_motion && stats.active) {
            return 1;
        }
        *why = "armed_differently";
        return 0;
    }
    if (!opred_armed || opred_mode != OPRED_PRESENT) {
        *why = "own_predict_present";
        return 0;
    }
    if (!stats.active || stats.slot < 1 || stats.slot > pilot_slot_count || stats.slot > PILOT_SLOTS ||
        !opred_slots[stats.slot - 1].own || !opred_slots[stats.slot - 1].enabled) {
        *why = "own_slot";
        return 0;
    }
    if (!othr_pins()) {
        *why = "pins";
        return 0;
    }
    othr_clear();
    othr_slot = stats.slot;
    othr_rows = rows;
    othr_motion = motion != 0;
    opred_throttle_path = othr_motion ? othr_motion_path : NULL;
    othr_armed = 1;
    othr_why = "armed";
    return 1;
}
/* At the stop: the hook out and own_predict's path unhooked. */
static void othr_restore(void) {
    othr_hook_uninstall();
    if (opred_throttle_path == othr_motion_path) {
        opred_throttle_path = NULL;
    }
    othr_armed = 0;
    othr_why = "stopped";
}
/* othr_status's fields smooth= to slope= */
static void othr_status_smooth(status_row *row) {
    status_key(row, "smooth");
    status_append_u64(row, othr_smooth_samples);
    status_append_text(row, "/");
    status_append_general(row, othr_smooth_err, 3);
    status_key(row, "order");
    status_append_u64(row, othr_order[0]);
    status_append_text(row, "/");
    status_append_u64(row, othr_order[1]);
    status_key(row, "motion");
    status_append_u64(row, othr_motion_paths);
    status_append_text(row, "/");
    status_append_u64(row, othr_motion_refused);
    status_append_text(row, "/");
    status_append_general(row, othr_motion_err, 3);
    status_append_text(row, "/");
    status_append_u64(row, othr_motion_samples);
    status_key(row, "motion_why");
    status_append_u64(row, othr_motion_why[0]);
    status_append_text(row, ",");
    status_append_u64(row, othr_motion_why[1]);
    status_append_text(row, ",");
    status_append_u64(row, othr_motion_why[2]);
    status_append_text(row, ",");
    status_append_u64(row, othr_motion_why[3]);
    status_append_text(row, ",");
    status_append_u64(row, othr_motion_why[4]);
    status_key(row, "slope");
    status_append_general(row, othr_slope[0], 4);
    status_append_text(row, ",");
    status_append_general(row, othr_slope[1], 4);
    status_append_text(row, ",");
    status_append_general(row, othr_slope[2], 4);
    status_append_text(row, ",");
    status_append_general(row, othr_slope[3], 4);
}
/* othr_status's fields hook= */
static void othr_status_hook(status_row *row) {
    status_key(row, "hook");
    status_append_int(row, othr_hooked);
    status_append_text(row, "/");
    status_append_int(row, othr_hook_restored);
    status_append_text(row, "/");
    status_append_u64(row, othr_hook_calls);
    status_append_text(row, "/");
    status_append_u64(row, othr_hook_short);
    status_append_text(row, "/");
    status_append_u64(row, othr_hook_thread);
}
/* The OWN_THROTTLE_STATUS row. */
static int othr_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", othr_armed);
    status_text(&row, "why", othr_why);
    status_uint(&row, "slot", othr_slot);
    status_uint(&row, "rows", othr_rows);
    status_int(&row, "motion", othr_motion);
    status_u64(&row, "calls", othr_calls);
    status_u64(&row, "adjusted", othr_adjusted);
    status_u64(&row, "outside", othr_outside);
    status_u64(&row, "stale", othr_stale);
    status_u64(&row, "frames", othr_frames);
    status_u64(&row, "partial", othr_partial);
    status_uint(&row, "grace", othr_grace);
    status_uint(&row, "lag", othr_lag_max);
    status_general(&row, "dt", othr_tick_dt(), 4);
    status_key(&row, "response");
    status_append_u64(&row, othr_resp_opened);
    status_append_text(&row, "/");
    status_append_u64(&row, othr_resp_led);
    for (unsigned i = 0; status_fits(&row) && i < OTHR_FITS; i++) {
        const othr_fit *f = &othr_fits[i];
        status_key(&row, othr_fit_names[i]);
        status_append_u64(&row, f->samples);
        status_append_text(&row, "/");
        status_append_int(&row, othr_fit_ready(f));
        status_append_text(&row, "/");
        status_append_general(&row, f->err, 3);
        status_append_text(&row, "/");
        status_append_general(&row, f->base, 3);
    }
    for (unsigned c = 0; status_fits(&row) && c < OTHR_CHANNELS; c++) {
        status_key(&row, othr_channel_names[c]);
        status_append_u64(&row, othr_confirmed[c]);
        status_append_text(&row, "/");
        status_append_u64(&row, othr_refused[c]);
        status_append_text(&row, "/");
        status_append_u64(&row, othr_unseen[c]);
    }
    status_key(&row, "abstain");
    for (unsigned a = 0; status_fits(&row) && a < OTHR_ABSTAINS; a++) {
        status_append_text(&row, a ? "," : "");
        status_append_text(&row, othr_abstain_names[a]);
        status_append_text(&row, ":");
        status_append_u64(&row, othr_abstains[a]);
    }
    othr_status_smooth(&row);
    othr_status_hook(&row);
    return status_end(&row);
}
