/* Own solver, part: slot 6: replays and the drawn path. */

/* ---- Slot 6: replays and the drawn path ---- */

static int osolv_chain(uint64_t from, uint64_t to) { /* the state at from and all that was put in up to to */
    const osolv_note *a = &osolv_notes[from % OSOLV_RING], *b = &osolv_notes[to % OSOLV_RING];
    if (!osolv_post(from) || !osolv_post(to) || a->block != b->block) {
        return 0;
    }
    for (uint64_t t = from + 1; t <= to; t++) {
        if (!osolv_between(t)) {
            return 0;
        }
    }
    return 1;
}
static int osolv_replay(uint64_t from, uint64_t to, int kind) {
    memcpy(osolv_work, osolv_post(from), sizeof(*osolv_work));
    const osolv_delta *held = osolv_between(from);
    for (uint64_t t = from + 1; t <= to; t++) {
        const osolv_delta *d = osolv_between(t);
        if (kind == OSOLV_REAL) {
            osolv_apply(osolv_work, d, 7u);
        } else {
            if (held) {
                osolv_apply(osolv_work, held, 1u << OSOLV_OTHER);
            }
            if (!osolv_clock(osolv_work)) {
                ++osolv_bad;
                return 0;
            }
            osolv_apply(osolv_work, d, 1u << OSOLV_WANTED);
            memset(osolv_work->acceleration, 0,
                   sizeof(osolv_work->acceleration)); /* as X4 does before every call */
        }
        if (!osolv_step()) {
            return 0;
        }
    }
    return 1;
}
/* The channel of an axis: linear x y z from x, y and the throttle; pitch yaw roll. */
static const unsigned osolv_channel[6] = {5u, 4u, 3u, 1u, 0u, 2u};
static double osolv_limit(const osolv_state *s, unsigned axis, int back) {
    float l;
    memcpy(&l,
           (const unsigned char *)s->words + (axis < 3 ? OSOLV_LIMITS + (back ? 0u : 12u) + 4u * axis
                                                       : OSOLV_LIMITS_TURN + 4u * (axis - 3u)),
           4);
    return isfinite(l) ? fabs((double)l) : 0.0;
}
/* X4's control scheme with assist: a channel times the limit of its direction. */
static double osolv_scheme(const osolv_state *s, unsigned axis, const double u[OPRED_CHANNELS]) {
    const double c = u[osolv_channel[axis]];
    return c * osolv_limit(s, axis, c < 0);
}
/* X4's autoroll (0xd94700 and 0xd9bdd0): 0 off in the options; else 2, rolling upright, while nobody rolls,
 * the ship is banked and its nose is less than 67.5 degrees up or down; else 1. Decided before every call,
 * from the pose the last one left. */
#define OSOLV_AUTOROLL 0x58u
static void osolv_autoroll(osolv_state *s, double roll) {
    int32_t mode;
    memcpy(&mode, (unsigned char *)s->words + OSOLV_AUTOROLL, 4);
    if (mode != 1 && mode != 2) {
        return;
    }
    mode = fabs(roll) < 1e-4 && fabs(atan2(-(double)s->pose[5], (double)s->pose[9])) > 1e-4 &&
                           fabs((double)s->pose[13]) < 0.9238795
                   ? 2
                   : 1;
    memcpy((unsigned char *)s->words + OSOLV_AUTOROLL, &mode, 4);
}
/* The path tick+1..tick+steps from the block after X4's call of step tick: the wanted velocities by the
 * scheme from u[k] (what X4 wanted beside it at tick stays: a boost's full speed, the collision assist),
 * everything else as at tick. Each step as long as it will be (the dynamic step rate, gate_tick_dt_at). */
static int osolv_predict(uint64_t tick, unsigned steps, const double u_now[OPRED_CHANNELS],
                         const double (*u)[OPRED_CHANNELS], predict_pose *path) {
    const osolv_state *base = osolv_post(tick);
    if (!base) {
        return 0;
    }
    double beside[6];
    for (unsigned i = 0; i < 6; i++) {
        beside[i] = osolv_wanted(base, i) - osolv_scheme(base, i, u_now);
    }
    memcpy(osolv_work, base, sizeof(*osolv_work));
    const osolv_delta *held = osolv_between(tick);
    double dt_here;
    memcpy(&dt_here, base->words + 2, 8);
    const double dt_then = gate_tick_dt_at(tick);
    for (unsigned k = 0; k < steps; k++) {
        const double dt_next = gate_tick_dt_at(tick + 1u + k);
        if (held) {
            osolv_apply(osolv_work, held, 1u << OSOLV_OTHER);
        }
        {
            const double d = dt_next == dt_then ? dt_here : dt_here * (dt_next / dt_then);
            memcpy(osolv_work->words + 2, &d, 8);
        }
        memset(osolv_work->acceleration, 0, sizeof(osolv_work->acceleration));
        osolv_autoroll(osolv_work, u[k][2]);
        if (!osolv_clock(osolv_work)) {
            ++osolv_bad;
            return 0;
        }
        for (unsigned i = 0; i < 6; i++) {
            if (!osolv_wish(i, osolv_scheme(base, i, u[k]) + beside[i])) {
                return 0;
            }
        }
        if (!osolv_step() || !predict_pose_from_bank(osolv_work->pose, &path[k])) {
            return 0;
        }
    }
    return 1;
}
/* The predictor asks (opred_solver_path) for this step's path, or for the step before's, continued. Near a
 * station or a capital ship X4 flies the ship in that object's space: the solver's pose is then another than
 * the drawn one, the turns and the moves the same but for the object's own motion. The path is laid from the
 * drawn pose by its body rates, with what the drawn ship moved otherwise in its last step added to each. Not
 * answered: the ship was placed elsewhere, or something else pushes it for the third step running (then the
 * solver does not know where it goes). */
#define OSOLV_SAME_P 0.02
#define OSOLV_SAME_A 2e-4
#define OSOLV_MOVED 5.0
#define OSOLV_DRIFT 500.0 /* m/s */
#define OSOLV_DRIFT_TURN 0.2 /* rad/s */
static int osolv_pushed(uint64_t tick) {
    for (uint64_t t = tick - 2u; t <= tick; t++) {
        const osolv_delta *d = osolv_between(t);
        if (!d || !(d->foreign_v > 0.05 || d->foreign_w > 0.005)) {
            return 0;
        }
    }
    return 1;
}
/* Flight without assist, by hand, outside a highway. */
static unsigned osolv_drive(const unsigned char *controller);
static int osolv_unassisted(const unsigned char *c) {
    const unsigned k = stats.slot;
    if (!c || (osolv_drive(c) & ~7u)) {
        return 0;
    }
    return !(k == 1 ? pnat_assist_of((void *)c) : pslots[k].assist[0]);
}
#define OSOLV_THRUST_MIN 0.3 /* m/s in a step: less is the rounding of the poses */
#define OSOLV_THRUST_MAX 20.0 /* more is a contact */
static int osolv_free_path(const unsigned char *c, uint64_t tick, unsigned steps,
                           const double u_now[OPRED_CHANNELS], const double (*u)[OPRED_CHANNELS],
                           const predict_pose *at, const double rates[OPRED_AXES], int again,
                           predict_pose *path) {
    float turns[12];
    double back[3], from[9], W[3] = {0}, b[3] = {0}, w[3];
    if (!c || !rates || !read_local(c + OSOLV_AT + OSOLV_TURNS, turns, sizeof(turns))) {
        return 0;
    }
    for (unsigned i = 0; i < 12; i++) {
        if (!isfinite(turns[i]) || !(fabsf(turns[i]) > 1e-3f) || fabsf(turns[i]) > 100.0f) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        back[i] = -rates[3 + i] * gate_tick_dt_at(tick);
    }
    predict_exp(back, from);
    double r[9];
    predict_mul(from, at->r, r); /* the step before's turn: predict_advance undone */
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned a = 0; a < 3; a++) {
            W[i] += rates[a] * r[3 * a + i];
        }
        w[i] = rates[3 + i];
    }
    const uint64_t last = tick - 1u;
    if (osolv_free[last % OSOLV_RING].tick == last) {
        double d[3];
        for (unsigned i = 0; i < 3; i++) {
            d[i] = W[i] - osolv_free[last % OSOLV_RING].w[i];
        }
        const double n = sqrt(predict_dot3(d, d));
        if (n > OSOLV_THRUST_MIN && n < OSOLV_THRUST_MAX) {
            for (unsigned a = 0; a < 3; a++) {
                b[a] = predict_dot3(d, at->r + 3 * a);
            }
        }
    }
    if (!again) {
        osolv_free[tick % OSOLV_RING].tick = tick;
        memcpy(osolv_free[tick % OSOLV_RING].w, W, sizeof(W));
    }
    predict_pose to = *at;
    for (unsigned k = 0; k < steps; k++) {
        const double *cmd = k ? u[k - 1] : u_now, dt = gate_tick_dt_at(tick + 1u + k);
        double v[OPRED_AXES];
        for (unsigned a = 0; a < 3; a++) {
            const double ch = cmd[osolv_channel[3 + a]],
                         want = ch * fabs((double)turns[(ch < 0 ? 0u : 3u) + a]);
            double d = want - w[a];
            const double top = fabs((double)turns[(d < 0 ? 6u : 9u) + a]) * dt;
            if (d > top) {
                d = top;
            }
            if (d < -top) {
                d = -top;
            }
            w[a] += d;
            v[3 + a] = w[a];
        }
        for (unsigned i = 0; i < 3; i++) {
            for (unsigned a = 0; a < 3; a++) {
                W[i] += b[a] * to.r[3 * a + i];
            }
        }
        for (unsigned a = 0; a < 3; a++) {
            v[a] = predict_dot3(W, to.r + 3 * a);
        }
        predict_advance(&to, v, dt);
        path[k] = to;
    }
    if (!again) {
        ++osolv_frees;
    }
    return 1;
}
static int osolv_path(uint64_t tick, unsigned steps, const double u_now[OPRED_CHANNELS],
                      const double (*u)[OPRED_CHANNELS], const predict_pose *at,
                      const double rates[OPRED_AXES], int again, predict_pose *path) {
    const double started = osolv_now_us();
    predict_pose here, last;
    double drift[OPRED_AXES] = {0};
    if (!osolv_armed || !osolv_draws || osolv_off || osolv_failed || !steps ||
        steps > OPRED_HORIZON_MAX + 1u || tick < 4 || tick != (again ? stats.issued - 1u : stats.issued)) {
        return 0;
    }
    if (again ? osolv_free[tick % OSOLV_RING].tick == tick
              : !osolv_post(tick) && osolv_unassisted(osolv_controller())) {
        return osolv_free_path(osolv_controller(), tick, steps, u_now, u, at, rates, again, path);
    }
    const int left = again && osolv_free[stats.issued % OSOLV_RING].tick ==
                                      stats.issued; /* the assist went off in this step */
    const osolv_state *post = osolv_post(tick), *before = osolv_post(tick - 1u);
    if (!post || (!left && !osolv_post(stats.issued)) || !predict_pose_from_bank(post->pose, &here)) {
        return 0;
    }
    if (osolv_pushed(stats.issued)) {
        ++osolv_pushes;
        return 0;
    }
    if (again && !left) {
        const osolv_delta *d = osolv_between(tick + 1u);
        if (!d || !(d->foreign_p <= OSOLV_MOVED)) {
            return 0;
        }
    }
    const int same =
            predict_distance(&here, at) <= OSOLV_SAME_P && predict_angle(here.r, at->r) <= OSOLV_SAME_A;
    if (!same) {
        const osolv_delta *d = osolv_between(tick);
        if (!before || !d || !(d->foreign_p <= OSOLV_MOVED) || !rates ||
            !predict_pose_from_bank(before->pose, &last)) {
            ++osolv_apart;
            return 0;
        }
        predict_rates(&last, &here, PREDICT_DT, drift);
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            drift[i] = rates[i] - drift[i];
        }
        if (!(sqrt(predict_dot3(drift, drift)) <= OSOLV_DRIFT) ||
            !(sqrt(predict_dot3(drift + 3, drift + 3)) <= OSOLV_DRIFT_TURN)) {
            ++osolv_apart;
            return 0;
        }
    }
    if (!osolv_predict(tick, steps, u_now, u, path)) {
        return 0;
    }
    if (!same) {
        predict_pose from = here, to = *at;
        for (unsigned k = 0; k < steps; k++) {
            double v[OPRED_AXES];
            predict_rates(&from, &path[k], PREDICT_DT, v);
            from = path[k];
            for (unsigned i = 0; i < OPRED_AXES; i++) {
                v[i] += drift[i];
            }
            predict_advance(&to, v, PREDICT_DT);
            path[k] = to;
        }
        ++osolv_laid;
    }
    ++*(again ? &osolv_continued : &osolv_drawn);
    const double us = osolv_now_us() - started;
    osolv_draw_us = again ? osolv_draw_us + us : us;
    if (again) {
        osolv_draw_sum += osolv_draw_us;
        if (osolv_draw_us > osolv_draw_max) {
            osolv_draw_max = osolv_draw_us;
        }
    }
    return 1;
}
