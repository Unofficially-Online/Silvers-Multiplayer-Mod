/* Own predict, part: the per-tick step of one slot (opred_slot_frame, slot 6). The C build (Rust:
 * steps_compute.rs). */

/* ---- The per-tick step of one slot ---- */

static void opred_slot_frame(unsigned index, uint64_t tick) {
    opred_slot *p = &opred_slots[index];
    const pilot_slot *s = &pilot_slots[index];
    const unsigned slot = index + 1;
    p->ready = 0;
    p->checked_now = 0;
    p->missing_now = 0;
    p->raw_valid = 0;
    opred_fold_applied(p, slot, tick);
    opred_entry *before = &p->ring[(tick - 1) % OPRED_RING];
    predict_pose pose;
    unsigned char *parent = NULL, *block = NULL;
    float raw[16];
    int cause = -1, sampled = 0, stale = 0, stopped = 0;
    if (s->dead || !s->resolved || !s->object) {
        cause = OPRED_RESET_DEAD;
    } else if (p->object && p->object != s->object) {
        cause = OPRED_RESET_SHIP;
    }
    if (cause != OPRED_RESET_DEAD) {
        sampled = opred_view(s->object, &parent, NULL, &block, raw) && predict_pose_from_bank(raw, &pose);
        if (!sampled) {
            cause = OPRED_RESET_READ;
        } else if (cause < 0 && p->parent && parent != p->parent) {
            cause = opred_carry(p, before, tick, &pose) ? -1 : OPRED_RESET_PARENT;
        } else if (cause < 0 && before->tick == tick - 1 && before->rates_valid) {
            /* A superhighway at a steady 10 km/s: the old 50 m test reset the predictor on every tick it
             * could check, so every other step was drawn without motion. A sample that holds the previous one
             * while the ship moved is continued from the previous step: once, never learnt from, never
             * scored, counted as stale. The test allows one and a half steps of the ship's own motion besides
             * the 50 m. */
            predict_pose expected = before->sim;
            predict_advance(&expected, before->rates, PREDICT_DT);
            const double step = sqrt(predict_dot3(before->rates, before->rates)) * PREDICT_DT;
            /* The same sample a second time: the ship stands. The continued step is taken back: at rest, no
             * change of the rates, nothing learnt from it. A single repeat is continued as before. */
            if (opred_stop_rule && before->synthetic && opred_same(raw, p->sim_floats)) {
                before->sim = pose;
                memset(before->rates, 0, sizeof(before->rates));
                stopped = 1;
                ++p->stopped;
            } else if (!before->synthetic && step > OPRED_STALE_MOTION && opred_same(raw, p->sim_floats)) {
                stale = 1;
                pose = expected;
                ++p->stale;
            } else if (predict_distance(&expected, &pose) > OPRED_TELEPORT + OPRED_TELEPORT_STEPS * step) {
                cause = OPRED_RESET_JUMP;
            }
        }
    }
    if (cause >= 0 && (cause != OPRED_RESET_DEAD || p->object)) {
        opred_reset(p, (unsigned)cause);
    }
    p->object = cause == OPRED_RESET_DEAD ? NULL : s->object;
    if (p->object) {
        const unsigned suit = opred_suit_of(p->object) ? 1u : 0u;
        if (suit != p->suit) {
            opred_suit_change(p, suit);
        }
    }
    if (!sampled) {
        p->parent = NULL;
        return;
    }
    if (p->suit) {
        ++p->suit_ticks;
    }
    p->parent = parent;
    opred_entry *now = &p->ring[tick % OPRED_RING];
    int have_before = before->tick == tick - 1 && before->valid;
    if (now->tick != tick) {
        memset(now, 0, sizeof(*now));
        now->tick = tick;
    } /* else: the prediction made for this tick stays */
    now->valid = 1;
    now->sim = pose;
    now->rates_valid = 0;
    now->synthetic = (unsigned)stale;
    ++p->samples;
    now->u_valid = opred_controls(slot, now->u, &now->flight);
    now->autopilot = opred_autopilot(slot) == 1;
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        p->rate[i].ap = opred_turns_rule && now->autopilot;
    }
    if (have_before) {
        predict_rates(&before->sim, &pose, PREDICT_DT, now->rates);
        now->rates_valid = 1;
    }
    /* Learn from this authoritative tick (flight control on at both ends). */
    int driven = have_before && before->u_valid && now->u_valid && before->flight && now->flight &&
                 !now->synthetic && !before->synthetic;
    if (driven) {
        opred_command_learn(&p->cmd, before->u, p->phi, now->u);
    }
    if (driven && before->rates_valid && now->rates_valid) {
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            opred_axis_learn(&p->axis[i], i, before->rates[i], before->u, now->u, now->rates[i]);
        }
    }
    const opred_entry *before2 = &p->ring[(tick - 2) % OPRED_RING];
    if (driven && tick >= 2 && before2->tick == tick - 2 && before2->valid && before2->u_valid &&
        before2->flight && before2->rates_valid && !before2->synthetic && before->rates_valid &&
        now->rates_valid) {
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            opred_rate_learn(&p->rate[i], i, before2->rates[i], before->rates[i], now->rates[i], before2->u,
                             before->u, now->u);
        }
    }
    if (!now->synthetic) {
        opred_check(p, now);
        opred_rate_score(p, now);
    }
    /* sim_floats: the block as sampled (slot 10 finds it there); p->sim: the pose predicted from (continued
     * when stale). */
    p->sim = pose;
    opred_floats(&pose, p->sim_floats);
    if (stale) {
        for (unsigned i = 0; i < 3; i++) {
            p->sim_floats[i] = raw[i];
            for (unsigned j = 0; j < 3; j++) {
                p->sim_floats[3 * (i + 1) + j] = raw[4 * (i + 1) + j];
            }
        }
    }
    if (!now->rates_valid) { /* no velocity yet: shown as simulated */
        p->display = pose;
        opred_floats(&pose, p->shown);
        memset(p->end_rates, 0, sizeof(p->end_rates));
        p->end = pose;
        p->have_end = 0;
        p->h_eff = 0;
        memset(&p->band, 0, sizeof(p->band));
        memset(&p->correction, 0, sizeof(p->correction)); /* the next tick starts its path afresh */
        p->display_tick = tick;
        p->ready = 1;
        p->lead_now_pos = p->lead_now_ang = 0;
        return;
    }
    /* Predict: the full horizon (measured) and the shown one (h_eff). */
    const unsigned h = opred_horizon;
    double u[OPRED_HORIZON_MAX][OPRED_CHANNELS], u_now[OPRED_CHANNELS];
    int model = now->u_valid && now->flight;
    if (now->u_valid) {
        memcpy(u_now, now->u, sizeof(u_now));
    } else {
        memset(u_now, 0, sizeof(u_now));
    }
    p->missing_now = opred_future(p, slot, tick, h, u_now, u);
    p->missing += p->missing_now;
    predict_pose full, dead, shown, cont;
    double rates_end[OPRED_AXES], speed = sqrt(predict_dot3(now->rates, now->rates));
    /* The rate models' state: this tick's change of every rate (none after a reset). */
    double dv_now[OPRED_AXES] = {0}, disp[3][OPRED_AXES];
    if (have_before && before->rates_valid) {
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            dv_now[i] = now->rates[i] - before->rates[i];
        }
    }
    const int path = model ? OPRED_PATH_CHOSEN : OPRED_PATH_DEAD;
    const double (*uu)[OPRED_CHANNELS] = (const double (*)[OPRED_CHANNELS])u;
    opred_run_from = tick;
    opred_run(p, path, &pose, now->rates, dv_now, uu, h, (double)h, &full, NULL, NULL, NULL, &p->nonfinite);
    opred_run(p, OPRED_PATH_DEAD, &pose, now->rates, NULL, NULL, 0, (double)h, &dead, NULL, NULL, disp[2],
              NULL);
    { /* the candidates of the per-axis choice, scored when tick+h arrives (opred_rate_score) */
        predict_pose scratch;
        opred_run(p, model ? OPRED_PATH_AXIS : OPRED_PATH_DEAD, &pose, now->rates, dv_now, uu, h, (double)h,
                  &scratch, NULL, NULL, disp[0], NULL);
        opred_run(p, model ? OPRED_PATH_RATE : OPRED_PATH_DEAD, &pose, now->rates, dv_now, uu, h, (double)h,
                  &scratch, NULL, NULL, disp[1], NULL);
    }
    /* The own ship flown by hand: X4's own flight instead of the models (determinism/flight/own_solver.h). */
    predict_pose solved[OPRED_HORIZON_MAX + 2], before_solved[OPRED_HORIZON_MAX + 2];
    const predict_pose models = full;
    double us[OPRED_HORIZON_MAX + 1][OPRED_CHANNELS]; /* this step's channels, then the commands */
    int solver = p->own && model && !now->autopilot && !now->synthetic && h >= 1 && h <= OPRED_HORIZON_MAX &&
                 opred_solver_path;
    if (solver) {
        const int sums = opred_sums(&p->held, u_now, &p->sums_differ);
        opred_held held = p->held;
        memcpy(us[0], u_now, sizeof(us[0]));
        memcpy(us + 1, u, h * sizeof(us[0]));
        for (unsigned k = 0; k < h; k++) {
            pstk_record r;
            if (opred_record_pending(slot, 1, tick + 1 + k, &r)) {
                opred_fold(&held, &r, NULL, NULL);
            }
            opred_mouse(&p->held, u_now, &held, sums, us[1 + k]);
        }
        solver = opred_solver_path(tick, h, u_now, (const double (*)[OPRED_CHANNELS])(us + 1), &pose,
                                   now->rates, 0, solved);
    }
    if (solver) {
        full = solved[h - 1];
        ++opred_solver_drawn;
    }
    if (p->own && (unsigned)solver != p->solver_was) {
        p->solver_was = (unsigned)solver;
        p->soft_until = tick + OPRED_SOFT_STEPS;
        ++opred_solver_switches;
        p->switched = tick;
    }
    p->rate_mask = 0;
    for (unsigned i = 0; model && i < OPRED_AXES; i++) {
        if (opred_rate_use(&p->rate[i])) {
            p->rate_mask |= 1u << i;
            ++p->rate[i].used;
        }
    }
    ++p->predictions;
    /* The lead's target: none at superhighway speeds (hysteresis), with the model off constant velocity or a
     * turn beyond the bound. */
    if (!p->suspended && speed > OPRED_SPEED_SUSPEND) {
        p->suspended = 1;
        ++p->suspends;
    } else if (p->suspended && speed < OPRED_SPEED_RESUME) {
        p->suspended = 0;
    }
    int bounded = predict_distance(&full, &dead) > OPRED_LEAD_POSITION ||
                  predict_angle(full.r, pose.r) > OPRED_LEAD_ANGLE;
    /* Trust: what no model of the controls foresees, a collision or the travel drive's engage and stop, makes
     * a prediction miss by up to its whole lead. A prediction that came due this tick further off than
     * OPRED_TRUST_POSITION plus 15 % of the lead stops the lead for 2h steps; it ramps down and back as ever.
     * */
    if (p->checked_now &&
        p->last_pos > OPRED_TRUST_POSITION + OPRED_TRUST_LEAD * predict_distance(&full, &pose)) {
        if (tick >= p->distrust_until) {
            ++p->distrusts;
        }
        p->distrust_until = tick + 2u * h;
    }
    if (tick < p->distrust_until) {
        bounded = 1;
        ++p->distrusted;
    }
    /* X4's own flight is not a model that can be lost: after a contact it goes on from the ship as it is now.
     * Its lead never stops in a fast turn, and the position is not held to 300 m near a station. */
    if (solver) {
        bounded = 0;
    }
    if (bounded) {
        ++p->bounded;
    }
    if (solver && p->suit) {
        ++p->suit_solver;
    }
    const int suit_off = p->suit && opred_suit_mode == OPRED_SUIT_OFF;
    double target = p->suspended || bounded || suit_off ? 0.0 : (double)h, previous = p->h_eff,
           h_eff = previous;
    if (h_eff < target) {
        h_eff += OPRED_RAMP;
        if (h_eff > target) {
            h_eff = target;
        }
    } else if (h_eff > target) {
        h_eff -= OPRED_RAMP;
        if (h_eff < target) {
            h_eff = target;
        }
    }
    double dv_end[OPRED_AXES];
    opred_run(p, path, &pose, now->rates, dv_now, uu, h, h_eff, &shown, rates_end, dv_end, NULL,
              &p->nonfinite);
    if (solver) {
        if (h_eff > 0) {
            opred_along(&pose, solved, h, h_eff, &shown, rates_end);
        }
        memset(dv_end, 0, sizeof(dv_end));
    }
    { /* The position lead's cap near large objects ('reach' above). */
        const double lead = predict_distance(&shown, &pose);
        const int clear = solver ? 1 : rdisp_clear_of(parent, s->object, pose.p, lead);
        ++p->clear[clear < 0 ? 0 : clear ? 2 : 1];
        if (clear >= 0 || tick >= p->carry_until) {
            p->cap = opred_cap_step(p->cap, lead, clear > 0, speed * PREDICT_DT);
        }
        if (opred_cap_apply(&shown, &pose, p->cap)) {
            ++p->capped;
        }
    }
    /* The previous display path continued to this tick's end time, on the newest command. */
    if (p->have_end) {
        double steps = 1.0 + h_eff - previous;
        if (steps < 0) {
            steps = 0;
        }
        const double (*last)[OPRED_CHANNELS] =
                h_eff > 0 ? (const double (*)[OPRED_CHANNELS]) & u[(unsigned)ceil(h_eff) - 1]
                          : (const double (*)[OPRED_CHANNELS]) & u_now;
        opred_run_from = tick - 1u + (uint64_t)ceil(previous);
        opred_run(p, path, &p->end, p->end_rates, p->end_dv, last, 1, steps, &cont, NULL, NULL, NULL,
                  &p->nonfinite);
        /* Drawn by the solver a step ago too: from that step's state with the commands expected then, and the
         * newest. Only a surprise is left (a contact; a command the pending inputs did not give, as the
         * command model learns a stick). */
        if (solver && p->solver_tick == tick - 1 && p->solver_h == h && before->tick == tick - 1 &&
            before->u_valid) {
            double ignored[OPRED_AXES], then[OPRED_HORIZON_MAX + 1][OPRED_CHANNELS];
            memcpy(then, p->solver_u, h * sizeof(then[0]));
            memcpy(then[h], us[h], sizeof(then[0]));
            if (before->rates_valid &&
                opred_solver_path(tick - 1, h + 1, before->u, (const double (*)[OPRED_CHANNELS])then,
                                  &before->sim, before->rates, 1, before_solved)) {
                opred_along(&before->sim, before_solved, h + 1, 1.0 + h_eff, &cont, ignored);
                opred_cap_apply(&cont, &pose, p->cap);
            }
        }
        double lambda = opred_tau_ms ? exp(-1000.0 * PREDICT_DT /
                                           ((double)opred_tau_ms * (tick < p->soft_until ? OPRED_SOFT : 1.0)))
                                     : 0.0;
        double spin = sqrt(predict_dot3(now->rates + 3, now->rates + 3));
        const double band_position =
                p->switched == tick ? 0.0
                                    : OPRED_BAND_POSITION +
                                              (opred_smooth_rule ? OPRED_BAND_MOTION : OPRED_BAND_FRACTION) *
                                                      speed * PREDICT_DT;
        const double band_angle =
                p->switched == tick ? 0.0 : OPRED_BAND_ANGLE + OPRED_BAND_FRACTION * spin * PREDICT_DT;
        int snapped = opred_smooth(&p->correction, &cont, &shown, lambda,
                                   OPRED_SNAP_POSITION + speed * PREDICT_DT, band_position, band_angle);
        if (snapped) {
            ++p->snaps;
        }
        if (opred_ramp_rule && !snapped) {
            opred_band_part(&cont, &shown, band_position, band_angle, &p->band);
        } else {
            memset(&p->band, 0, sizeof(p->band));
        }
    } else {
        memset(&p->correction, 0, sizeof(p->correction));
        memset(&p->band, 0, sizeof(p->band));
    }
    predict_pose display;
    predict_offset_apply(&shown, &p->correction, &display);
    opred_run_from = 0;
    if (solver) {
        p->solver_tick = tick;
        p->solver_h = h;
        memcpy(p->solver_u, us + 1, h * sizeof(us[0]));
    }
    p->end = shown;
    memcpy(p->end_rates, rates_end, sizeof(rates_end));
    memcpy(p->end_dv, dv_end, sizeof(dv_end));
    p->h_eff = h_eff;
    p->have_end = 1;
    p->display = display;
    opred_floats(&display, p->shown);
    p->display_tick = tick;
    p->ready = 1;
    p->lead_now_pos = predict_distance(&display, &pose);
    p->lead_now_ang = predict_angle(display.r, pose.r);
    p->raw_autopilot = opred_autopilot(slot);
    p->raw_sample = stale ? 1u : stopped ? 2u : 0u;
    p->raw_valid = 1;
    p->raw_flight = now->u_valid ? now->flight : 2u;
    memcpy(p->raw_u, u_now, sizeof(p->raw_u));
    memcpy(p->raw_v, now->rates, sizeof(p->raw_v));
    predict_rates(&pose, &display, 1.0, p->raw_lead);
    opred_stat_add(&p->lead_pos, p->lead_now_pos, NULL);
    opred_stat_add(&p->lead_ang, p->lead_now_ang, NULL);
    /* Store the predictions for tick+h. */
    opred_entry *target_entry = &p->ring[(tick + h) % OPRED_RING];
    memset(target_entry, 0, sizeof(*target_entry));
    target_entry->tick = tick + h;
    target_entry->predicted = 1;
    target_entry->made = tick;
    target_entry->made_old = models;
    target_entry->old_valid = 1;
    target_entry->made_pose[PREDICT_MODEL] = full;
    target_entry->made_pose[PREDICT_DEAD] = dead;
    target_entry->made_pose[PREDICT_NONE] = pose;
    target_entry->made_pose[PREDICT_DISPLAY] = display;
    target_entry->display_valid = fabs(h_eff - (double)h) < 1e-9;
    memcpy(target_entry->disp, disp, sizeof(disp));
    target_entry->disp_valid = model;
}
