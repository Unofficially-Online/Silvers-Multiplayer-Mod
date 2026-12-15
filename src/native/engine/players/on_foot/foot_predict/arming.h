/* Foot predict, part: arming, status, rows. */

/* ---- Arming, status, rows ---- */

static int fpred_mode_of(const char *text, size_t length) {
    if (text && length == 7 && !memcmp(text, "present", 7)) {
        return FPRED_PRESENT;
    }
    if (text && length == 7 && !memcmp(text, "observe", 7)) {
        return FPRED_OBSERVE;
    }
    return FPRED_OFF;
}
static void fpred_slot_init(fpred_slot *p) {
    memset(p, 0, sizeof(*p));
    p->lag = 1;
    p->epoch = 1;
    p->ready_p = p->ready_a = 1;
    p->gain[0] = FPRED_MOUSE;
    p->gain[1] = -FPRED_MOUSE;
    /* X4's own (head): ln of 4, 4, 2 m/s, x 2, x 0.5, x 0.5, x 1 */
    static const double prior[FPRED_FEATURES] = {1.3862943611,  1.3862943611,  0.6931471806, 0.6931471806,
                                                 -0.6931471806, -0.6931471806, 0.0},
                        spread[FPRED_FEATURES] = {0.25, 0.25, 0.25, 0.1, 0.1, 0.1, 0.1};
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        p->theta[i] = prior[i];
        p->P[i * FPRED_FEATURES + i] = spread[i];
    }
}
/* gate.foot_predict(mode): before the start (with stage 2, gate.render_camera, armed); afterwards the same
 * mode only. Reads no engine memory. */
static int fpred_arm(int mode, int started) {
    if (mode != FPRED_PRESENT && mode != FPRED_OBSERVE) {
        return 0;
    }
    if (started) {
        return fpred_armed && fpred_mode == mode;
    }
    if (!rdisp_camera_mode) {
        fpred_stage = "refused";
        return 0;
    }
    fpred_mode = mode;
    fpred_armed = 1;
    fpred_stage = "armed";
    fpred_rows_on = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        fpred_slot_init(&fpred_slots[k]);
    }
    fpred_samples = fpred_steps = fpred_predictions = fpred_short = fpred_frames = fpred_drawn = fpred_snaps =
            fpred_norecord = fpred_lag_switches = 0;
    fpred_bank_starts = fpred_checked = fpred_corr_n = fpred_last_tick = fpred_row_seq = fpred_eased = 0;
    memset(fpred_resets, 0, sizeof(fpred_resets));
    memset(fpred_guards, 0, sizeof(fpred_guards));
    fpred_walls_met = 0;
    fpred_corr_m_sum = fpred_corr_m_max = fpred_corr_rad_sum = fpred_corr_rad_max = fpred_err_m_sum =
            fpred_err_m_max = fpred_err_rad_sum = fpred_err_rad_max = 0;
    fpred_frame_valid = fpred_last_valid = fpred_lat_open = 0;
    fpred_lat_timeouts = 0;
    fpred_raw_ok = 0;
    fpred_raw_tick = fpred_live_frames = 0;
    memset(fpred_raw_fit, 0, sizeof(fpred_raw_fit));
    fpred_shift = 0;
    fpred_live_now = 0;
    fpred_step_cp_m = fpred_step_cr_rad = 0;
    fpred_step_n = 0;
    memset(fpred_raw, 0, sizeof(fpred_raw));
    memset(fpred_sens, 0, sizeof(fpred_sens));
    memset(fpred_raw_yes, 0, sizeof(fpred_raw_yes));
    memset(fpred_raw_against, 0, sizeof(fpred_raw_against));
    memset(fpred_raw_none, 0, sizeof(fpred_raw_none));
    memset(fpred_lat_n, 0, sizeof(fpred_lat_n));
    memset(fpred_lat_ms, 0, sizeof(fpred_lat_ms));
    memset(fpred_lat_ticks, 0, sizeof(fpred_lat_ticks));
    return 1;
}
/* gate.foot_predict_rows(): a FOOT_PREDICT_ROW per step, after gate.foot_predict. */
static int fpred_rows_arm(int started) {
    if (!fpred_armed) {
        return 0;
    }
    if (started) {
        return fpred_rows_on;
    }
    fpred_rows_on = 1;
    return 1;
}
/* The session's stop: nothing is drawn any more (the module writes nothing of its own; stage 2 puts its bank
 * back). */
static void fpred_restore(void) {
    wsm_restore();
    fpred_frame_valid = 0;
    if (fpred_armed && strcmp(fpred_stage, "failed")) {
        fpred_stage = "stopped";
    }
}
static int fpred_row_text(uint64_t seq, char *out, size_t capacity, uint64_t *next) {
    if (seq >= fpred_row_seq) {
        return 0;
    }
    if (fpred_row_seq - seq > FPRED_ROWS) {
        seq = fpred_row_seq - FPRED_ROWS;
    }
    const fpred_row *r = &fpred_ring[seq % FPRED_ROWS];
    status_row row = status_begin(out, capacity);
    status_u64(&row, "seq", r->seq);
    status_u64(&row, "tick", r->tick);
    status_uint(&row, "lag", r->lag);
    status_uint(&row, "h", r->h);
    status_uint(&row, "got", r->got);
    status_fixed(&row, "lead", r->lead, 2);
    status_uint(&row, "ready", r->ready);
    status_key(&row, "keys");
    status_append_text(&row, "0x");
    status_append_hex_digits(&row, r->keys, 3);
    status_fixed(&row, "speed", r->speed, 3);
    status_fixed(&row, "corr_mm", r->corr_m * 1000.0, 1);
    status_fixed(&row, "corr_mrad", r->corr_rad * 1000.0, 2);
    status_fixed(&row, "err_mm", r->err_m * 1000.0, 1);
    status_fixed(&row, "err_mrad", r->err_rad * 1000.0, 2);
    status_fixed(&row, "now_mm", r->now_m * 1000.0, 1);
    status_fixed(&row, "now_mrad", r->now_rad * 1000.0, 2);
    status_fixed(&row, "yaw_rate", r->yaw_rate, 3);
    status_uint(&row, "guard", r->guard);
    *next = seq + 1;
    return status_end(&row);
}
/* fpred_status's fields samples= to guards= */
static void fpred_status_samples(status_row *row) {
    status_u64(row, "samples", fpred_samples);
    status_u64(row, "steps", fpred_steps);
    status_u64(row, "predictions", fpred_predictions);
    status_u64(row, "short", fpred_short);
    status_u64(row, "checked", fpred_checked);
    status_u64(row, "frames", fpred_frames);
    status_u64(row, "drawn", fpred_drawn);
    status_key(row, "resets");
    status_append_text(row, fpred_reset_names[0]);
    status_append_text(row, ":");
    status_append_u64(row, fpred_resets[0]);
    status_append_text(row, ",");
    status_append_text(row, fpred_reset_names[1]);
    status_append_text(row, ":");
    status_append_u64(row, fpred_resets[1]);
    status_append_text(row, ",");
    status_append_text(row, fpred_reset_names[2]);
    status_append_text(row, ":");
    status_append_u64(row, fpred_resets[2]);
    status_append_text(row, ",");
    status_append_text(row, fpred_reset_names[3]);
    status_append_text(row, ":");
    status_append_u64(row, fpred_resets[3]);
    status_u64(row, "snaps", fpred_snaps);
    status_u64(row, "eased", fpred_eased);
    status_key(row, "guards");
    status_append_text(row, "seat:");
    status_append_u64(row, fpred_guards[0]);
    status_append_text(row, ",stuck:");
    status_append_u64(row, fpred_guards[1]);
    status_append_text(row, ",pushed:");
    status_append_u64(row, fpred_guards[2]);
}
/* fpred_status's fields raw= to judged= */
static void fpred_status_part(status_row *row) {
    status_append_text(row, "/");
    status_append_int(row, fpred_raw_sign(0));
    status_append_text(row, ",");
    status_append_int(row, fpred_raw_sign(1));
    status_append_text(row, "/");
    status_append_u64(row, fpred_live_frames);
    status_int(row, "raw", fpred_raw_ok);
    status_key(row, "sens");
    status_append_general(row, fpred_sens[0], 3);
    status_append_text(row, ",");
    status_append_general(row, fpred_sens[1], 3);
    status_key(row, "judged");
    status_append_fixed(row, fpred_raw_yes[0], 1);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_raw_against[0], 1);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_raw_none[0], 1);
    status_append_text(row, ",");
    status_append_fixed(row, fpred_raw_yes[1], 1);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_raw_against[1], 1);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_raw_none[1], 1);
}
/* The own slot's turn models, mouse and rate gains, and its speeds by movement. */
static void fpred_status_turns(status_row *row, const fpred_slot *p) {
    status_key(row, "turn_on");
    status_append_general(row, p->turn_on[0][0], 3);
    status_append_text(row, ",");
    status_append_general(row, p->turn_on[0][3], 3);
    status_append_text(row, ",");
    status_append_general(row, p->turn_on[0][8], 3);
    status_append_text(row, "/");
    status_append_fixed(row, p->turn_on_n[0][0], 0);
    status_key(row, "turn_off");
    status_append_general(row, p->turn_off[0][0], 3);
    status_append_text(row, ",");
    status_append_general(row, p->turn_off[0][3], 3);
    status_append_text(row, ",");
    status_append_general(row, p->turn_off[0][8], 3);
    status_append_text(row, "/");
    status_append_fixed(row, p->turn_off_n[0][0], 0);
    status_key(row, "mouse");
    status_append_general(row, fpred_mouse_gain(p, 0), 5);
    status_append_text(row, ",");
    status_append_general(row, fpred_mouse_gain(p, 1), 5);
    status_key(row, "rate");
    status_append_general(row, fpred_fit_gain(&p->rate[0]), 4);
    status_append_text(row, ",");
    status_append_general(row, fpred_fit_gain(&p->rate[1]), 4);
    status_key(row, "rate_acc");
    status_append_general(row, p->rate_acc[0], 4);
    status_append_text(row, ",");
    status_append_general(row, p->rate_acc[1], 4);
    status_key(row, "speed");
    status_append_fixed(row, exp(p->theta[0]), 3);
    status_append_text(row, ",");
    status_append_fixed(row, exp(p->theta[1]), 3);
    status_append_text(row, ",");
    status_append_fixed(row, exp(p->theta[2]), 3);
    status_fixed(row, "run", exp(p->theta[3]), 3);
    status_fixed(row, "slow", exp(p->theta[4]), 3);
    status_fixed(row, "crouch", exp(p->theta[5]), 3);
    status_fixed(row, "both", exp(p->theta[6]), 3);
}
/* The fits used per speed, the signs, the response, the walls and the pitch limit. */
static void fpred_status_fits(status_row *row, const fpred_slot *p, unsigned walls) {
    status_key(row, "fits");
    status_append_uint(row, p->used[0]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[1]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[2]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[3]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[4]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[5]);
    status_append_text(row, ",");
    status_append_uint(row, p->used[6]);
    status_key(row, "sign");
    status_append_format(row, "%+.0f", p->sign[0]); /* the sign always: no typed appender writes it */
    status_append_text(row, ",");
    status_append_format(row, "%+.0f", p->sign[1]); /* the sign always: no typed appender writes it */
    status_fixed(row, "acc_k", fpred_response(), 3);
    status_key(row, "walls");
    status_append_uint(row, walls);
    status_append_text(row, "/");
    status_append_u64(row, fpred_walls_met);
    status_int(row, "small", p->small);
    status_fixed(row, "pitch_max", p->pitch_max, 3);
}
/* The prediction and correction errors and the display and simulation latencies; c, k, ld, ls: the counts
 * they are averaged over (1 when there is none). */
static void fpred_status_errors(status_row *row, const fpred_slot *p, double c, double k, double ld,
                                double ls) {
    status_key(row, "err_m");
    status_append_fixed(row, p->err_p.model, 4);
    status_append_text(row, "/");
    status_append_fixed(row, p->err_p.hold, 4);
    status_key(row, "err_rad");
    status_append_fixed(row, p->err_a.model, 5);
    status_append_text(row, "/");
    status_append_fixed(row, p->err_a.hold, 5);
    status_fixed(row, "err_n", p->err_p.n, 0);
    status_key(row, "model_m");
    status_append_fixed(row, fpred_err_m_sum / k, 4);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_err_m_max, 4);
    status_key(row, "model_rad");
    status_append_fixed(row, fpred_err_rad_sum / k, 5);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_err_rad_max, 5);
    status_key(row, "corr_m");
    status_append_fixed(row, fpred_corr_m_sum / c, 4);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_corr_m_max, 4);
    status_key(row, "corr_rad");
    status_append_fixed(row, fpred_corr_rad_sum / c, 5);
    status_append_text(row, "/");
    status_append_fixed(row, fpred_corr_rad_max, 5);
    status_u64(row, "corr_n", fpred_corr_n);
    status_fixed(row, "lat_disp_ms", fpred_lat_ms[0] / ld, 1);
    status_fixed(row, "lat_disp_ticks", fpred_lat_ticks[0] / ld, 2);
    status_fixed(row, "lat_sim_ms", fpred_lat_ms[1] / ls, 1);
    status_fixed(row, "lat_sim_ticks", fpred_lat_ticks[1] / ls, 2);
    status_key(row, "lat_n");
    status_append_u64(row, fpred_lat_n[0]);
    status_append_text(row, "/");
    status_append_u64(row, fpred_lat_n[1]);
    status_u64(row, "lat_timeouts", fpred_lat_timeouts);
    status_key(row, "live");
    status_append_int(row, p->live);
}
static int fpred_status(char *out, size_t capacity) {
    const unsigned slot = fpred_own();
    const fpred_slot *p = &fpred_slots[slot >= 1 && slot <= PILOT_SLOTS ? slot : 0];
    const double c = fpred_corr_n ? (double)fpred_corr_n : 1.0,
                 k = fpred_checked ? (double)fpred_checked : 1.0;
    unsigned walls = 0;
    for (unsigned i = 0; i < FPRED_WALLS; i++) {
        if (p->walls[i].room) {
            ++walls;
        }
    }
    const double ld = fpred_lat_n[0] ? (double)fpred_lat_n[0] : 1.0,
                 ls = fpred_lat_n[1] ? (double)fpred_lat_n[1] : 1.0;
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode",
                fpred_mode == FPRED_PRESENT   ? "present"
                : fpred_mode == FPRED_OBSERVE ? "observe"
                                              : "off");
    status_int(&row, "armed", fpred_armed);
    status_text(&row, "stage", fpred_stage);
    status_uint(&row, "slot", slot);
    status_u64(&row, "tick", fpred_last_tick);
    status_uint(&row, "lag", p->lag);
    status_uint(&row, "h", p->h);
    status_fixed(&row, "lead", p->lead, 2);
    status_key(&row, "ready");
    status_append_text(&row, p->ready_p ? "p" : "-");
    status_append_text(&row, p->ready_a ? "a" : "-");
    fpred_status_samples(&row);
    status_uint(&row, "guard", p->guard);
    status_u64(&row, "lag_switches", fpred_lag_switches);
    status_u64(&row, "bank_starts", fpred_bank_starts);
    status_u64(&row, "norecord", fpred_norecord);
    fpred_status_turns(&row, p);
    fpred_status_fits(&row, p, walls);
    fpred_status_errors(&row, p, c, k, ld, ls);
    fpred_status_part(&row);
    return status_end(&row);
}
