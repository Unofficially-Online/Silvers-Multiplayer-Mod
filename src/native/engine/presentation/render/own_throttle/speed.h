/* Own throttle, part: the speed shown. own_predict's command path, and the answers of the HUD's call. */

/* ---- The motion: own_predict's command path for the smoothed throttle ---- */

#define OTHR_MOTION_READY 30u
/* Why the path was not given (status motion_why=): not armed or another slot, too few samples, abstained,
 * partial, non-finite. */
static uint64_t othr_motion_why[5];
/* own_predict's command path for the own slot: the predicted smoothed throttle at T+1..T+h. */
static unsigned othr_motion_path(unsigned slot, uint64_t tick, unsigned h, double *path) {
    if (!othr_armed || !othr_motion || slot != othr_slot || !h || h > OTHR_PATH_MAX) {
        ++othr_motion_why[0];
        return 0;
    }
    if (othr_motion_samples < OTHR_MOTION_READY) {
        ++othr_motion_why[1];
        return 0;
    }
    const opred_slot *p = &opred_slots[slot - 1];
    if (opred_command_ready(&p->cmd, 3) && othr_motion_err > p->cmd.err_model[3] && othr_motion_err > 1e-9) {
        ++othr_motion_refused;
        return 0;
    }
    othr_bank b;
    double s = 0;
    unsigned partial = 0;
    if (othr_predict(slot, tick, h, &b, &s, path, &partial) != OTHR_ABSTAINS) {
        ++othr_motion_why[2];
        return 0;
    }
    if (partial) {
        ++othr_motion_why[3];
        return 0;
    }
    for (unsigned k = 0; k < h; k++) {
        if (!isfinite(path[k])) {
            ++othr_motion_why[4];
            return 0;
        }
    }
    ++othr_motion_paths;
    return h;
}

/* ---- The HUD's call: slot 6, the own slot's presentation ---- */

/* own_predict's displayed forward speed less the simulated one (the step it shows, or the one before when
 * this tick's has not been made yet: the HUD asked before the probe's frame). */
static int othr_display_dv(unsigned slot, uint64_t T, double *dv, double *accel) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const opred_slot *p = &opred_slots[slot - 1];
    if (!p->enabled || !p->ready || !p->have_end || (p->display_tick != T && p->display_tick + 1 != T)) {
        return 0;
    }
    const opred_entry *e = &p->ring[p->display_tick % OPRED_RING],
                      *before = &p->ring[(p->display_tick - 1) % OPRED_RING];
    if (e->tick != p->display_tick || !e->rates_valid || !isfinite(p->end_rates[2]) ||
        !isfinite(e->rates[2])) {
        return 0;
    }
    *dv = p->end_rates[2] - e->rates[2];
    *accel = before->tick + 1 == e->tick && before->rates_valid && isfinite(before->rates[2])
                     ? e->rates[2] - before->rates[2]
                     : 0.0;
    return 1;
}
/* in: GetPlayerSpeed's actual, targeted, m/s, boosting, travel; out: what the HUD shows. 1 when the own slot
 * answered. */
static int othr_speed(const double in[5], double out[5]) {
    memcpy(out, in, 5 * sizeof(double));
    ++othr_calls;
    if (!othr_armed || !opred_armed || !stats.active || join_catching_up()) {
        return 0;
    }
    const unsigned k = othr_slot;
    if (pstk_scope_slot || (k == 1 ? pres_open != 0 : (!pres_open || pres_slot != k))) {
        ++othr_outside;
        return 0;
    }
    const uint64_t T = pstk_frame_tick;
    if (!T || T + 1 < stats.issued || T > stats.issued) {
        ++othr_stale;
        return 0;
    }
    for (unsigned i = 0; i < 5; i++) {
        if (!isfinite(in[i])) {
            return 0;
        }
    }
    const unsigned char b_sim = in[3] != 0.0, tr_sim = in[4] != 0.0;
    othr_obs *o = &othr_obs_ring[T % OTHR_RING];
    o->tick = T;
    o->actual = (float)in[0];
    o->targeted = (float)in[1];
    o->mps = in[2];
    o->boost = b_sim;
    o->travel = tr_sim;
    o->valid = 1;
    othr_level_note(OTHR_BOOST, T, b_sim);
    othr_level_note(OTHR_TRAVEL, T, tr_sim);
    othr_bank b;
    double s_pred = 0.0;
    unsigned partial = 0;
    const unsigned why = othr_predict(k, T, pilot_delay, &b, &s_pred, NULL, &partial);
    if (why < OTHR_ABSTAINS) {
        ++othr_abstains[why];
    }
    if (partial) {
        ++othr_partial;
    }
    int bi = 0, ti = 0;
    const unsigned char b_shown = othr_channel(OTHR_BOOST, k, T, b_sim, othr_toggle(), &bi),
                        tr_shown = othr_channel(OTHR_TRAVEL, k, T, tr_sim, 0, &ti);
    double targeted = in[1];
    if (tr_shown) {
        targeted = 2.0;
    } else if (b_shown) {
        targeted = 1.0;
    } else if (why == OTHR_ABSTAINS) {
        targeted = s_pred;
    } else if ((tr_sim || b_sim) && why != OTHR_ABSTAIN_READ) {
        targeted = b.desired; /* shown off: vfunc13's answer without it */
    }
    out[1] = othr_clamp(targeted, -1.0, 3.0);
    out[3] = b_shown;
    out[4] = tr_shown;
    /* The speed of the drawn ship only where it makes an own throttle change immediate: inside the response,
     * from half a metre per second, the finite differences' noise. Elsewhere the number is the simulation's,
     * as player 1's: own_predict's response model drifts at rest. Never with the travel drive charging or
     * running, simulated or shown, and never from travel speeds. The m/s answer moves by whole numbers. */
    double dv = 0.0, accel = 0.0;
    const double trend = why == OTHR_ABSTAINS ? s_pred - (double)b.s : 0.0;
    const int have_dv =
            !tr_sim && !tr_shown && fabs(in[2]) < OTHR_DV_SPEED_MAX && othr_display_dv(k, T, &dv, &accel);
    /* The response: only an own pending input opens it; boost, travel, a setpoint this module does not
     * predict (the autopilot, matching speed, ...), a setpoint that moved otherwise (a refused input), the
     * target's speed reached, no speeding up towards it OTHR_RESP_GRACE ticks after the last input, or
     * OTHR_RESP_MAX ticks end it. */
    const double gap = othr_resp.target - in[0];
    const int toward = fabs(gap) >= OTHR_RESP_REACHED ? (gap > 0 ? 1 : -1) : 0;
    if (why != OTHR_ABSTAINS || tr_sim || tr_shown || b_sim || b_shown) {
        othr_resp.active = 0;
    } else if (fabs(trend) >= OTHR_ZERO) {
        if (!othr_resp.active) {
            ++othr_resp_opened;
        }
        othr_resp.active = 1;
        othr_resp.last = T;
        othr_resp.target = s_pred;
    } else if (othr_resp.active &&
               (fabs((double)b.s - othr_resp.target) >= OTHR_ZERO || !toward ||
                T > othr_resp.last + OTHR_RESP_MAX ||
                (T > othr_resp.last + OTHR_RESP_GRACE && accel * toward < OTHR_ACCEL_MIN))) {
        othr_resp.active = 0;
    }
    /* Inside it, the drawn ship's speed towards the target's and never past it, within the throttle's range
     * (the actual answer -1..1, where the learnt slope converts): the number reaches the simulation's as the
     * ship reaches the target. */
    const double gap_now = othr_resp.target - in[0];
    const int direction = othr_resp.active && fabs(gap_now) >= OTHR_RESP_REACHED ? (gap_now > 0 ? 1 : -1) : 0;
    const unsigned seg = in[0] < 0 ? 0u : 1u;
    if (have_dv && direction && in[0] >= -1.0 && in[0] <= 1.0 && othr_slope_known[seg] &&
        othr_slope[seg] > 0 && fabs(dv) >= OTHR_DV_MIN && (dv > 0 ? 1 : -1) == direction) {
        const double room = gap_now / othr_slope[seg]; /* m/s to the target's speed */
        if (direction > 0 && dv > room) {
            dv = room;
        }
        if (direction < 0 && dv < room) {
            dv = room;
        }
        out[0] = othr_clamp(in[0] + dv * othr_slope[seg], -1.0, 1.0);
        out[2] = in[2] + nearbyint(dv);
        ++othr_resp_led;
    }
    int changed = 0;
    for (unsigned i = 0; i < 5; i++) {
        if (out[i] != in[i]) {
            changed = 1;
        }
    }
    if (changed) {
        ++othr_adjusted;
    }
    if (othr_last.tick != T) {
        othr_last.calls = 0;
        othr_last.mps_lo = othr_last.mps_hi = in[2];
        othr_last.shown_lo = othr_last.shown_hi = out[2];
    }
    ++othr_last.calls;
    if (in[2] < othr_last.mps_lo) {
        othr_last.mps_lo = in[2];
    }
    if (in[2] > othr_last.mps_hi) {
        othr_last.mps_hi = in[2];
    }
    if (out[2] < othr_last.shown_lo) {
        othr_last.shown_lo = out[2];
    }
    if (out[2] > othr_last.shown_hi) {
        othr_last.shown_hi = out[2];
    }
    othr_last.tick = T;
    othr_last.s_sim = b.s;
    othr_last.s_shown = s_pred;
    othr_last.t_sim = in[1];
    othr_last.t_shown = out[1];
    othr_last.actual_sim = in[0];
    othr_last.actual_shown = out[0];
    othr_last.mps_sim = in[2];
    othr_last.mps_shown = out[2];
    othr_last.dv = dv;
    othr_last.b_sim = b_sim;
    othr_last.b_shown = b_shown;
    othr_last.tr_sim = tr_sim;
    othr_last.tr_shown = tr_shown;
    othr_last.valid = changed || bi || ti;
    othr_last.resp = othr_resp.active;
    othr_last.resp_target = othr_resp.target;
    return 1;
}
