/* Own predict, part: a slot's reset, its carry over a zone border, the folds of applied records
 * and the check of a prediction that came due. */

/* ---- A slot's reset, zone carry, folds and checks ---- */

static void opred_reset(opred_slot *p, unsigned cause) {
    memset(p->ring, 0, sizeof(p->ring));
    memset(&p->correction, 0, sizeof(p->correction));
    memset(&p->band, 0, sizeof(p->band));
    p->have_end = 0;
    p->h_eff = 0;
    p->ready = 0;
    p->prev_valid = 0;
    p->suspended = 0;
    p->cap = OPRED_LEAD_POSITION;
    p->distrust_until = 0;
    if (cause < OPRED_RESETS) {
        ++p->resets[cause];
    }
}
/* Over a zone border at tick (before: the step before, in the old zone; pose: now, in the new one): 1 when
 * the lead is kept. */
static int opred_carry(opred_slot *p, opred_entry *before, uint64_t tick, const predict_pose *pose) {
    if (!opred_zones_rule || before->tick != tick - 1 || !before->valid || !before->rates_valid ||
        before->synthetic) {
        return 0;
    }
    const double speed = sqrt(predict_dot3(before->rates, before->rates));
    if (!(speed >= OPRED_CARRY_MIN && speed <= OPRED_SPEED_SUSPEND)) {
        return 0;
    }
    double w[3], e[9];
    for (unsigned i = 0; i < 3; i++) {
        w[i] = -before->rates[3 + i] * PREDICT_DT;
    }
    predict_exp(w, e);
    predict_mul(e, pose->r, before->sim.r);
    predict_orthonormalize(before->sim.r); /* predict_advance, undone */
    for (unsigned i = 0; i < 3; i++) {
        before->sim.p[i] =
                pose->p[i] - (before->rates[0] * before->sim.r[i] + before->rates[1] * before->sim.r[3 + i] +
                              before->rates[2] * before->sim.r[6 + i]) *
                                     PREDICT_DT;
    }
    before->synthetic = 1;
    for (uint64_t t = tick; t <= tick + OPRED_HORIZON_MAX; t++) { /* predicted in the old zone */
        opred_entry *ahead = &p->ring[t % OPRED_RING];
        if (ahead->tick == t) {
            ahead->predicted = ahead->display_valid = ahead->disp_valid = 0;
        }
    }
    p->have_end = 0;
    p->prev_valid = 0;
    p->frame_rot_valid = 0;
    memset(&p->correction, 0, sizeof(p->correction));
    p->carry_until = tick + OPRED_CARRY_CLEAR;
    ++p->carried;
    return 1;
}
/* Fold the records applied since the last tick into the held controls (a gap over the ring
 * restarts them). */
static void opred_fold_applied(opred_slot *p, unsigned slot, uint64_t tick) {
    if (!p->held_tick || tick <= p->held_tick || tick - p->held_tick > PSTK_RING / 2) {
        memset(&p->held, 0, sizeof(p->held));
        p->held_tick = tick - 1;
    }
    for (uint64_t t = p->held_tick + 1; t <= tick; t++) {
        pstk_record r;
        if (opred_record_applied(slot, t, &r)) {
            opred_fold(&p->held, &r, &p->actions, &p->edges);
        } else {
            int wheel = opred_index(pstk_replay_ranges, OPRED_RANGES, 0xa);
            if (wheel >= 0) {
                p->held.range[wheel] = 0.0f;
            }
        }
    }
    p->held_tick = tick;
    opred_features(&p->held, p->phi);
}
static void opred_check(opred_slot *p, const opred_entry *now) {
    p->checked_now = 0;
    p->last_shown_pos = p->last_shown_ang = -1;
    if (!now->predicted || now->made + opred_horizon != now->tick) {
        return;
    }
    for (unsigned k = 0; k < PREDICT_KINDS; k++) {
        if (k == PREDICT_DISPLAY && !now->display_valid) {
            continue;
        }
        double dp = predict_distance(&now->made_pose[k], &now->sim),
               da = predict_angle(now->made_pose[k].r, now->sim.r);
        opred_stat_add(&p->pos[k], dp, opred_pos_edges);
        opred_stat_add(&p->ang[k], da, NULL);
        if (k == PREDICT_MODEL) {
            p->last_pos = dp;
            p->last_ang = da;
        }
        if (k == PREDICT_DISPLAY) {
            p->last_shown_pos = dp;
            p->last_shown_ang = da;
        }
    }
    p->old_pos = now->old_valid ? predict_distance(&now->made_old, &now->sim) : p->last_pos;
    p->old_ang = now->old_valid ? predict_angle(now->made_old.r, now->sim.r) : p->last_ang;
    ++p->checked;
    p->checked_now = 1;
}
