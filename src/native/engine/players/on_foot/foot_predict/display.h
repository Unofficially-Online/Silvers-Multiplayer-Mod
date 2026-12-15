/* Foot predict, part: the display. */

/* ---- The display ---- */

/* The path at q (ticks after the step): before 0 back along the last step's motion, past the end on along its
 * last step. */
static void fpred_path_at(const fpred_slot *p, double q, rdisp_xf *out) {
    const unsigned n = p->path_n;
    if (q <= 0 || !n) {
        if (p->path_motion) {
            rdisp_advance(&p->path[0], p->path_dp, p->path_w, q < 0 || !n ? (q < 1 ? q : 1.0) : 0.0, out);
        } else {
            *out = p->path[0];
        }
        return;
    }
    if (q >= (double)n) {
        fpred_between(&p->path[n - 1], &p->path[n], 1.0 + q - (double)n, out);
        return;
    }
    const unsigned i = (unsigned)floor(q);
    fpred_between(&p->path[i], &p->path[i + 1], q - (double)i, out);
}
/* What is shown at q: the place there, and the view's direction one step before, or at q with the mouse since
 * the step known (live); never past the path's end. */
static void fpred_shown_at(const fpred_slot *p, double q, rdisp_xf *out) {
    rdisp_xf turn;
    double r = p->live ? q : q - 1.0;
    if (r > (double)p->path_n) {
        r = (double)p->path_n;
    }
    fpred_path_at(p, q, out);
    fpred_path_at(p, r, &turn);
    memcpy(out->r, turn.r, sizeof(turn.r));
    if (p->small) { /* in a cockpit near the walker, softly */
        double d[3], m = 0;
        for (unsigned k = 0; k < 3; k++) {
            d[k] = out->t[k] - p->path[0].t[k];
            m += d[k] * d[k];
        }
        m = sqrt(m);
        if (m > 1e-6) {
            const double f = FPRED_SMALL_M * (1.0 - exp(-m / FPRED_SMALL_M)) / m;
            for (unsigned k = 0; k < 3; k++) {
                out->t[k] = p->path[0].t[k] + d[k] * f;
            }
        }
    }
}
/* What the frame at stage 2's offset s_cam (s_time: the display clock's, for the decay) shows of the own
 * camera. */
static void fpred_eval_view(const fpred_slot *p, double s_cam, double s_time, rdisp_xf *out,
                            const pflook_spread *spread) {
    const double q = p->lead + s_cam, dt = gate_tick_dt();
    fpred_shown_at(p, q, out);
    if (p->path_model_p && q > 0 && p->path_n) {
        for (unsigned i = 0; i < 3; i++) {
            out->t[i] += p->path_up[i] * p->path_v_un * dt * (s_cam - fpred_shift);
        }
    }
    /* A part the model does not draw (not ready, or held back by the guard), whatever the lead of the other
     * part: the place as stage 2's own camera has it, the step's pose on along its last motion by s. */
    if (!p->path_model_p || !p->path_model_a) {
        rdisp_xf x;
        if (p->path_motion) {
            rdisp_advance(&p->path[0], p->path_dp, p->path_w, s_cam, &x);
        } else {
            x = p->path[0];
        }
        if (!p->path_model_p) {
            memcpy(out->t, x.t, sizeof(x.t));
        }
        if (!p->path_model_a) { /* the turn: between the last two steps, never past */
            if (p->path_motion) {
                rdisp_advance(&p->path[0], p->path_dp, p->path_w, s_cam < 1.0 ? s_cam - 1.0 : 0.0, &x);
            }
            memcpy(out->r, x.r, sizeof(x.r));
        }
    }
    /* Keep the endpoint of the full record in the model. Only the frame withholds a remainder. */
    if (spread && spread->active) {
        memcpy(out->r, p->path[p->path_n].r, sizeof(out->r));
        if (spread->left[0] != 0) {
            fpred_turn_rows(out, p->path_up, -spread->left[0]);
        }
        if (spread->left[1] != 0) {
            fpred_pitch_by(out, p->path_up, -spread->left[1]);
        }
    } else if (spread && spread->was_active && s_cam < 0) {
        memcpy(out->r, p->path[p->path_n - 1].r, sizeof(out->r));
    }
    const double since = s_time - p->s0_time,
                 f = exp(-(since > 0 ? since : 0.0) * dt * 1000.0 / FPRED_TAU_MS);
    double w[3] = {p->cr[0] * f, p->cr[1] * f, p->cr[2] * f}, e[9];
    for (unsigned i = 0; i < 3; i++) {
        out->t[i] += p->cp[i] * f;
    }
    predict_exp(w, e);
    predict_mul(e, out->r, out->r);
}
static void fpred_eval(const fpred_slot *p, double s_cam, double s_time, rdisp_xf *out) {
    fpred_eval_view(p, s_cam, s_time, out, NULL);
}
static int fpred_idle(const fpred_slot *p) {
    return p->lead <= 0 && fpred_dot(p->cp, p->cp) < 1e-8 && fpred_dot(p->cr, p->cr) < 1e-10 &&
           !(p->path_motion &&
             fpred_dot(p->path_w, p->path_w) > 1e-14); /* a turn: stage 2 would draw it on past the step */
}
static void fpred_row_add(const fpred_slot *p, uint64_t n, unsigned got, double corr_m, double corr_rad,
                          double err_m, double err_rad) {
    if (!fpred_rows_on) {
        return;
    }
    fpred_row *r = &fpred_ring[fpred_row_seq % FPRED_ROWS];
    const fpred_in *in = fpred_in_at(p, n);
    r->seq = fpred_row_seq;
    r->tick = n;
    r->lag = p->lag;
    r->h = p->h;
    r->got = got;
    r->ready = (unsigned)(p->ready_p ? 1 : 0) | (unsigned)(p->ready_a ? 2 : 0);
    r->lead = p->lead;
    r->speed = p->have_v ? sqrt(fpred_dot(p->v, p->v)) : 0.0;
    r->corr_m = corr_m;
    r->corr_rad = corr_rad;
    r->err_m = err_m;
    r->err_rad = err_rad;
    r->now_m = p->now_m;
    r->now_rad = p->now_rad;
    r->yaw_rate = p->rate_last_valid ? p->rate_last[0] : 0.0;
    r->guard = p->guard;
    r->keys = 0;
    if (in) {
        r->keys = (unsigned)(in->fwd > 0) | (unsigned)(in->fwd < 0) << 1 | (unsigned)(in->strafe < 0) << 2 |
                  (unsigned)(in->strafe > 0) << 3 | (unsigned)in->run << 4 | (unsigned)in->slow << 5 |
                  (unsigned)in->crouch << 6 | (unsigned)(in->mouse[0] != 0 || in->mouse[1] != 0) << 7 |
                  (unsigned)(in->turn != 0) << 8 | (unsigned)(in->look != 0) << 9;
    }
    ++fpred_row_seq;
}
/* The step's prediction: the path through the records not in the camera yet, the lead, the correction. */
static void fpred_predict(fpred_slot *p, unsigned slot, uint64_t n, double s_cam, double s_time) {
    const double dt = gate_tick_dt(), *u = p->up;
    const unsigned lag = p->lag;
    unsigned h = pilot_delay + lag, got = 0;
    double turn[2] = {0, 0};
    if (h > FPRED_HORIZON_MAX) {
        h = FPRED_HORIZON_MAX;
    }
    rdisp_xf model[FPRED_HORIZON_MAX + 1];
    model[0] = p->pose;
    const fpred_in *start = n > lag ? fpred_in_at(p, n - lag) : NULL;
    if (start) {
        fpred_bank bank = p->hist_bank[(n - lag) % FPRED_HIST];
        fpred_state st;
        st.pose = p->pose;
        memset(st.v, 0, sizeof(st.v));
        st.rate[0] = st.rate[1] = 0;
        if (p->have_v) {
            for (unsigned i = 0; i < 3; i++) {
                st.v[i] = p->have_want ? p->want[i] : p->v[i] - fpred_dot(p->v, u) * u[i];
            }
        }
        if (p->have_motion) {
            for (unsigned axis = 0; axis < 2; axis++) { /* a key or stick turn under way keeps its rate */
                int keys = 0;
                for (unsigned j = 0; j < fpred_quiet_ticks() && !keys; j++) {
                    const fpred_in *q = n > lag + j ? fpred_in_at(p, n - lag - j) : NULL;
                    keys = q && (axis ? q->look : q->turn) != 0;
                }
                if (keys && p->rate_last_valid) {
                    const double r = p->rate_last[axis];
                    st.rate[axis] = fabs(r) < 0.05 ? 0.0 : r > 20 ? 20 : r < -20 ? -20 : r;
                }
            }
        }
        for (unsigned axis = 0; axis < 2;
             axis++) { /* where the start's key stands in its press or after its release */
            const double u0 = axis ? start->look : start->turn;
            st.u_prev[axis] = u0;
            st.age[axis] = 0;
            st.rel_age[axis] = FPRED_RESP;
            st.rel_rate[axis] = 0;
            for (unsigned j = 1; j < FPRED_RESP + 1; j++) {
                const fpred_in *q = n > lag + j ? fpred_in_at(p, n - lag - j) : NULL;
                if (!q) {
                    break;
                }
                const double was = axis ? q->look : q->turn;
                if (u0 != 0) {
                    if (was != u0) {
                        break;
                    }
                    ++st.age[axis];
                } else if (was != 0) {
                    st.rel_age[axis] = j - 1;
                    st.rel_rate[axis] = p->rel_rate[axis];
                    break;
                }
            }
        }
        for (unsigned k = 1; k <= h; k++) {
            const uint64_t t = n - lag + k;
            fpred_in in;
            if (t <= n) {
                const fpred_in *q = fpred_in_at(p, t);
                if (!q) {
                    break;
                }
                in = *q;
                bank = p->hist_bank[t % FPRED_HIST];
            } else {
                pstk_record r;
                if (!opred_record_pending(slot, 1, t, &r)) {
                    break;
                }
                fpred_fold(&bank, &r, t, &in);
            }
            const int mouse = pflook.spread_on && k == h &&
                              (in.mouse[0] || in.mouse[1] || p->spread.left[0] || p->spread.left[1]);
            fpred_tick_model(p, &in, u, &st, mouse ? turn : NULL);
            fpred_wall_clip(p, n, st.pose.t);
            model[k] = st.pose;
            got = k; /* the walk goes on from the wall, not from behind it */
        }
        ++fpred_predictions;
    }
    if (got < h) {
        ++fpred_short;
    }
    if (got) {
        fpred_check *c = &p->checks[(n + got) % FPRED_CHECKS];
        c->due = n + got;
        c->epoch = p->epoch;
        c->model = model[got];
        c->hold = p->pose;
    }
    /* The last step's display (before the path is replaced): its continuation at this frame, its path's end
     * and parts. */
    rdisp_xf cont, old_end;
    const int had = p->path_valid && p->path_tick + 1 == n && p->path_epoch == p->epoch;
    const double lead_was = had ? p->lead : 0.0;
    double cp_was[3], cr_was[3], f_was = 1.0;
    memcpy(cp_was, p->cp, sizeof(cp_was));
    memcpy(cr_was, p->cr, sizeof(cr_was));
    const unsigned old_n = had ? p->path_n : 0;
    const int old_p = had && p->path_model_p, old_a = had && p->path_model_a;
    if (had) {
        fpred_eval(p, s_cam + 1.0, s_time + 1.0, &cont);
        old_end = p->path[old_n];
        const double since = s_time + 1.0 - p->s0_time;
        f_was = exp(-(since > 0 ? since : 0.0) * dt * 1000.0 / FPRED_TAU_MS);
    }
    /* The new path: per part the model's while ready, else the last step's motion (at most one step on). */
    rdisp_xf dr;
    if (p->have_motion) {
        rdisp_advance(&p->pose, p->dp, p->w, 1.0, &dr);
    } else {
        dr = p->pose;
    }
    p->live =
            !pflook.spread_on && p->ready_a && got && ((fpred_raw_ok && fpred_raw_k(0) != 0) || pflook_now());
    p->path_model_p = p->ready_p && !p->guard;
    p->path_model_a = p->ready_a;
    p->path_n = got;
    p->h = h;
    p->path_motion = p->have_motion;
    p->path_v_un = p->v_un;
    memcpy(p->path_dp, p->dp, sizeof(p->dp));
    memcpy(p->path_w, p->w, sizeof(p->w));
    memcpy(p->path_up, u, sizeof(p->path_up));
    for (unsigned k = 0; k <= got; k++) {
        const rdisp_xf *base = k ? &dr : &p->pose;
        memcpy(p->path[k].t, p->path_model_p ? model[k].t : base->t, sizeof(p->path[k].t));
        memcpy(p->path[k].r, p->path_model_a ? model[k].r : base->r, sizeof(p->path[k].r));
    }
    double target = p->path_model_p || p->path_model_a ? (double)got : 0.0,
           lead = lead_was + (target > lead_was ? FPRED_RAMP : -FPRED_RAMP);
    if (fabs(target - lead_was) <= FPRED_RAMP) {
        lead = target;
    }
    if (had && got && target > lead_was && old_n &&
        (!p->have_motion || (rdisp_norm3(p->dp) < 1e-4 &&
                             rdisp_norm3(p->w) < 1e-5))) { /* nothing moves: the whole lead at once */
        int still = 1;
        for (unsigned k = 0; k < lead_was + 1 && k < got && still; k++) {
            still = fpred_distance(model[k].t, p->pose.t) < 1e-4 &&
                    predict_angle(model[k].r, p->pose.r) < 1e-5;
        }
        if (still && fpred_distance(model[got - 1].t, p->pose.t) < 1e-4 &&
            predict_angle(model[got - 1].r, p->pose.r) < 1e-5) {
            lead = target;
        }
    }
    if (!had || lead < 0) {
        lead = 0; /* after a reset: from the simulated camera, the lead ramps again from the next step */
    }
    if (lead > (double)got) {
        lead = (double)got;
    }
    p->lead = lead;
    p->s0_time = s_time;
    memset(p->cp, 0, sizeof(p->cp));
    memset(p->cr, 0, sizeof(p->cr));
    double corr_m = 0, corr_rad = 0;
    if (had && (lead_was > 0 || lead > 0)) {
        /* The display stays continuous, except for what the inputs new to this step change: per part, where
         * the last path and this one used the model, the correction is the last one (decayed) plus the
         * misprediction (the last path's end against this path one tick earlier: the same camera tick from
         * the same inputs) plus the lead's change; a part drawn from the last step's motion is kept
         * continuous at this frame. */
        rdisp_xf raw, a, b, c;
        double e[9];
        fpred_eval(p, s_cam, s_time, &raw);
        const int overlap = old_n >= 1 && old_n - 1 <= got;
        if (overlap) {
            fpred_path_at(p, (double)(old_n - 1), &a);
            fpred_shown_at(p, lead_was + s_cam, &b);
            fpred_shown_at(p, lead + s_cam, &c);
        }
        /* A part drawn as stage 2 draws it in both (not modelled): its correction decays, nothing new (stage
         * 2's own frames). */
        if (overlap && old_p && p->path_model_p) {
            double m[3];
            for (unsigned i = 0; i < 3; i++) {
                m[i] = old_end.t[i] - a.t[i];
                p->cp[i] = cp_was[i] * f_was + m[i] + b.t[i] - c.t[i];
            }
            corr_m = sqrt(fpred_dot(m, m));
        } else if (!old_p && !p->path_model_p) {
            for (unsigned i = 0; i < 3; i++) {
                p->cp[i] = cp_was[i] * f_was;
            }
        } else {
            for (unsigned i = 0; i < 3; i++) {
                p->cp[i] = cont.t[i] - raw.t[i];
            }
            corr_m = sqrt(fpred_dot(p->cp, p->cp));
        }
        if (!old_a && !p->path_model_a) {
            for (unsigned i = 0; i < 3; i++) {
                p->cr[i] = cr_was[i] * f_was;
            }
        } else if (overlap && old_a && p->path_model_a) {
            double m[3], r[3], w[3], em[9], er[9], ew[9], t9[9];
            predict_mul_transposed(old_end.r, a.r, e);
            predict_log(e, m);
            predict_mul_transposed(b.r, c.r, e);
            predict_log(e, r);
            for (unsigned i = 0; i < 3; i++) {
                w[i] = cr_was[i] * f_was;
            }
            predict_exp(w, ew);
            predict_exp(m, em);
            predict_exp(r, er);
            predict_mul(ew, em, t9);
            predict_mul(t9, er, e);
            predict_log(e, p->cr);
            corr_rad = sqrt(fpred_dot(m, m));
        } else {
            predict_mul_transposed(cont.r, raw.r, e);
            predict_log(e, p->cr);
            corr_rad = sqrt(fpred_dot(p->cr, p->cr));
        }
        /* Larger than any walk's error: taken at once; large but a walk's: eased like any other (counted). */
        const double cpn = sqrt(fpred_dot(p->cp, p->cp)), crn = sqrt(fpred_dot(p->cr, p->cr));
        if (cpn > FPRED_SNAP_M || crn > FPRED_SNAP_RAD) {
            memset(p->cp, 0, sizeof(p->cp));
            memset(p->cr, 0, sizeof(p->cr));
            ++fpred_snaps;
        } else if (corr_m > FPRED_BIG_M || corr_rad > FPRED_BIG_RAD) {
            ++fpred_eased;
        }
        if (cpn <= FPRED_SNAP_M && crn <= FPRED_SNAP_RAD && lead_was > 0 &&
            lead == lead_was) { /* the prediction's own error (the lead steady) */
            ++fpred_corr_n;
            fpred_corr_m_sum += corr_m;
            fpred_corr_rad_sum += corr_rad;
            if (corr_m > fpred_corr_m_max) {
                fpred_corr_m_max = corr_m;
            }
            if (corr_rad > fpred_corr_rad_max) {
                fpred_corr_rad_max = corr_rad;
            }
        }
    } else if (had) {
        for (unsigned i = 0; i < 3; i++) {
            p->cp[i] = cp_was[i] * f_was;
            p->cr[i] = cr_was[i] * f_was;
        } /* at lead 0: the rest decays */
    }
    fpred_step_cp_m = sqrt(fpred_dot(p->cp, p->cp));
    fpred_step_cr_rad = sqrt(fpred_dot(p->cr, p->cr));
    ++fpred_step_n;
    p->path_valid = 1;
    p->path_tick = n;
    p->path_epoch = p->epoch;
    if (pflook.spread_on && fpred_mode == FPRED_PRESENT) {
        if (got && got == h && p->path_model_a && lead == (double)got) {
            pflook_begin(&p->spread, turn);
        } else {
            memset(&p->spread, 0, sizeof(p->spread));
        }
    }
    fpred_row_add(p, n, got, corr_m, corr_rad, p->err_p.model, p->err_a.model);
}
/* A movement key pressed while standing: its record is the newest pending one (captured in this tick). */
static void fpred_latency_step(const fpred_slot *p, unsigned slot, uint64_t n) {
    if (fpred_lat_open) {
        if (!fpred_lat_sim_done && fpred_distance(p->pose.t, fpred_lat_ref[1]) > FPRED_LAT_M) {
            fpred_lat_sim_done = 1;
            ++fpred_lat_n[1];
            fpred_lat_ms[1] += (double)(rf_qpc() - fpred_lat_t0) * 1000.0 / (double)rf_freq();
            fpred_lat_ticks[1] += (double)(n - fpred_lat_tick);
        }
        if (fpred_lat_disp_done && fpred_lat_sim_done) {
            fpred_lat_open = 0;
        } else if (n > fpred_lat_tick + FPRED_LAT_TICKS) {
            fpred_lat_open = 0;
            ++fpred_lat_timeouts;
        }
        return;
    }
    if (!p->have_v || !fpred_last_valid) {
        return;
    }
    double vh[3];
    for (unsigned i = 0; i < 3; i++) {
        vh[i] = p->v[i] - fpred_dot(p->v, p->up) * p->up[i];
    }
    if (sqrt(fpred_dot(vh, vh)) > 0.05) {
        return;
    }
    pstk_record r;
    if (!opred_record_pending(slot, 1, n + pilot_delay, &r)) {
        return;
    }
    for (unsigned i = 0; i < r.count && i < PSTK_EVENTS_MAX; i++) {
        const pstk_event *e = &r.events[i];
        if (e->kind != PSTK_STATE || !e->value ||
            !(e->id == 0x1a || e->id == 0x1b || e->id == 0x20 || e->id == 0x21 || e->id == 0x57)) {
            continue;
        }
        fpred_lat_open = 1;
        fpred_lat_disp_done = fpred_lat_sim_done = 0;
        fpred_lat_tick = n;
        fpred_lat_t0 = rf_qpc();
        memcpy(fpred_lat_ref[0], fpred_last_pos, sizeof(fpred_last_pos));
        memcpy(fpred_lat_ref[1], p->pose.t, sizeof(p->pose.t));
        return;
    }
}
static unsigned fpred_own(void) {
    return pstk_capture_slot ? pstk_capture_slot : 1u;
}
/* The step's sample (rdisp_sample_camera, slot 10 entry of the step frame): this client's own player walks
 * (anchor, room: entry 1's and entry 2's keys, m2: entry 2) or not (NULL); landed: it landed at this step;
 * air: in the air (1), on the ground (0), unknown (-1). */
static void fpred_sample(unsigned char *anchor, unsigned char *room, const rdisp_xf *m2, int landed,
                         int air) {
    if (!fpred_armed || fpred_mode == FPRED_OFF) {
        return;
    }
    const unsigned slot = fpred_own();
    if (slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    fpred_slot *p = &fpred_slots[slot];
    const uint64_t n = stats.issued;
    const double dt = gate_tick_dt();
    ++fpred_samples;
    fpred_last_tick = n;
    fpred_bank_to(p, slot, n);
    if (!m2 || !room || !anchor) {
        if (p->have) {
            fpred_reset(p, FPRED_RESET_WALK);
        }
        p->have = 0;
        p->path_valid = 0;
        fpred_lat_open = 0;
        return;
    }
    int cont = p->have && p->tick + 1 == n && p->anchor == anchor && p->room == room;
    if (!p->have) {
        p->guard = fpred_seat_ticks();
        p->guard_at = n;
        ++fpred_guards[0];
    } /* the walk begins (got up from a seat): X4 moves the player */
    if (p->have && !cont) {
        fpred_reset(p, p->tick + 1 != n ? FPRED_RESET_GAP : FPRED_RESET_ROOM);
    }
    const rdisp_xf was = p->pose;
    double u[3];
    int met = 0;
    fpred_up(m2, u);
    p->have_motion = 0;
    if (cont) {
        double dp[3], w[3];
        rdisp_motion_of(&was, m2, dp, w);
        if (rdisp_norm3(dp) > FPRED_STEP_M || rdisp_norm3(w) > FPRED_STEP_RAD) {
            fpred_reset(p, FPRED_RESET_STEP);
            cont = 0;
        } else {
            if (landed) {
                dp[1] = 0; /* a landing: along the floor only, as stage 2 draws it */
            }
            memcpy(p->dp, dp, sizeof(dp));
            memcpy(p->w, w, sizeof(w));
            p->have_motion = 1;
            memcpy(p->v_prev, p->v, sizeof(p->v));
            p->have_v_prev = p->have_v;
            for (unsigned i = 0; i < 3; i++) {
                p->v[i] = dp[i] / dt;
            }
            p->have_v = 1;
            fpred_guard_step(
                    p,
                    n); /* before the learning: a step the walk keys did not make teaches nothing of the walk */
            fpred_learn(p, &was, m2, n, u);
            met = 1;
            /* The vertical: along the floor with the walk, or drawn at s (a jump, a fall, a lift). */
            double vh[3];
            const double vv = fpred_dot(p->v, u), vv_prev = p->have_v_prev ? fpred_dot(p->v_prev, u) : vv;
            for (unsigned i = 0; i < 3; i++) {
                vh[i] = p->v[i] - vv * u[i];
            }
            const double nh = sqrt(fpred_dot(vh, vh));
            const int in_air = air == 1 || (air < 0 && fabs(vv - vv_prev) / dt > 3.0);
            if (!in_air && nh > 0.3 &&
                fabs(vv) <= 1.2 * nh) { /* walking on the floor: its gradient along this step's walk */
                double d[3];
                for (unsigned i = 0; i < 3; i++) {
                    d[i] = vh[i] / nh;
                }
                const double was = fpred_dot(p->grad, d);
                for (unsigned i = 0; i < 3; i++) {
                    p->grad[i] = (p->grad[i] - was * d[i]) * FPRED_GRAD_FADE + vv / nh * d[i];
                }
                p->slope = 1;
                p->v_un = 0;
            } else if (!in_air && nh <= 0.3 && fabs(vv) <= 0.05 + 1.2 * nh) {
                p->slope = 1;
                p->v_un = 0;
            } /* standing, starting, stopping: kept */
            else {
                p->slope = 0;
                p->v_un = vv;
            } /* in the air, a lift: drawn at s */
            fpred_check_due(p, n, m2);
        }
        fpred_commit(p, n);
    }
    if (!cont) {
        p->have_v = p->have_v_prev = 0;
        p->slope = 0;
        p->v_un = 0;
        memset(p->grad, 0, sizeof(p->grad));
    }
    p->have = 1;
    p->tick = n;
    p->anchor = anchor;
    p->room = room;
    p->pose = *m2;
    memcpy(p->up, u, sizeof(u));
    p->small = fpred_small_place();
    if (met) {
        fpred_wall_step(p, n);
    }
    ++fpred_steps;
    fpred_raw_judge(slot, n);
    fpred_predict(p, slot, n, rdisp_s_camera + fpred_shift, rdisp_s_time + fpred_shift);
    fpred_latency_step(p, slot, n);
}
static void fpred_frame_mouse(void) {
    int c[2] = {0, 0};
    float sens[2] = {0, 0};
    fpred_raw_ok = fpred_raw_read(c, sens);
    fpred_raw_tick = stats.issued;
    memcpy(fpred_raw, c, sizeof(c));
    memcpy(fpred_sens, sens, sizeof(sens));
}

/* Consume either the post-record look or raw motion, never both. */
static void fpred_preview(const fpred_slot *p, rdisp_xf *x) {
    fpred_live_now = 0;
    fpred_frame_mouse();
    double look[2];
    const int now = pflook_pending(look);
    if (p->live && p->path_n && p->lead >= (double)p->path_n &&
        (now ? look[0] != 0 || look[1] != 0 : fpred_raw_ok && (fpred_raw[0] || fpred_raw[1]))) {
        double dpsi, dtheta;
        if (now) {
            dpsi = p->gain[0] * look[0];
            dtheta = p->gain[1] * look[1];
        } else {
            dpsi = p->gain[0] * (double)fpred_sens[0] * (fpred_raw_k(0) * (double)fpred_raw[0]);
            dtheta = p->gain[1] * (double)fpred_sens[1] * (fpred_raw_k(1) * (double)fpred_raw[1]);
        }
        fpred_turn_rows(x, p->path_up, dpsi);
        const double theta = fpred_pitch(x, p->path_up), limit = fpred_pitch_limit(p);
        double next = theta + dtheta;
        if (next > limit) {
            next = limit;
        }
        if (next < -limit) {
            next = -limit;
        }
        if (dtheta != 0 && (fabs(theta) <= limit || fabs(next) < fabs(theta))) {
            fpred_pitch_by(x, p->path_up, next - theta);
        }
        predict_orthonormalize(x->r);
        ++fpred_live_frames;
        fpred_live_now = 1;
    }
}

/* Every frame of the step (rdisp_enter, before stage 2 decides what it draws): the shown own camera, kept for
 * rdisp_cam_apply; the latency's frame side. */
static void fpred_frame(double s_cam, double s_time) {
    fpred_frame_valid = 0;
    if (!fpred_armed || fpred_mode == FPRED_OFF) {
        return;
    }
    const unsigned slot = fpred_own();
    if (slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    fpred_slot *p = &fpred_slots[slot];
    if (!p->path_valid || p->path_tick != stats.issued) {
        fpred_last_valid = 0;
        return;
    }
    rdisp_xf x;
    pflook_spread *spread = pflook.spread_on && p->spread.expected ? &p->spread : NULL;
    if (spread) {
        pflook_picture(spread);
    }
    fpred_eval_view(p, s_cam, s_time, &x, spread);
    ++fpred_frames;
    fpred_preview(p, &x);
    if (fpred_lat_open && !fpred_lat_disp_done && fpred_distance(x.t, fpred_lat_ref[0]) > FPRED_LAT_M) {
        fpred_lat_disp_done = 1;
        ++fpred_lat_n[0];
        fpred_lat_ms[0] += (double)(rf_qpc() - fpred_lat_t0) * 1000.0 / (double)rf_freq();
        fpred_lat_ticks[0] += (double)(stats.issued - fpred_lat_tick);
        if (fpred_lat_sim_done) {
            fpred_lat_open = 0;
        }
    }
    memcpy(fpred_last_pos, x.t, sizeof(fpred_last_pos));
    fpred_last_shown = x;
    fpred_last_valid = 1;
    if (fpred_mode == FPRED_PRESENT && !fpred_idle(p)) {
        fpred_frame_pose = x;
        fpred_frame_valid = 1;
    }
}
/* Stage 2 draws the own walking camera from this frame's prediction (rdisp_enter, rdisp_cam_apply). */
static int fpred_leads(void) {
    return fpred_frame_valid;
}
static int fpred_pose(rdisp_xf *out) {
    if (!fpred_frame_valid) {
        return 0;
    }
    *out = fpred_frame_pose;
    ++fpred_drawn;
    return 1;
}
