/* Foot predict, part: the model, its checks and readiness. */

/* ---- The model ---- */

static void fpred_fit_add(fpred_fit *f, double x, double y) {
    f->sxx = FPRED_FORGET * f->sxx + x * x;
    f->sxy = FPRED_FORGET * f->sxy + x * y;
    f->syy = FPRED_FORGET * f->syy + y * y;
    f->n = FPRED_FORGET * f->n + 1.0;
    f->moved = FPRED_FORGET * f->moved + (x != 0 ? 1.0 : 0.0);
}
static unsigned fpred_quiet_ticks(void) {
    return (unsigned)ceil(FPRED_QUIET_S / gate_tick_dt());
}
static double fpred_fit_gain(const fpred_fit *f) {
    return f->sxx > 1e-12 ? f->sxy / f->sxx : 0.0;
}
static double fpred_fit_unexplained(const fpred_fit *f) {
    const double r = f->sxx > 1e-12 ? f->syy - f->sxy * f->sxy / f->sxx : f->syy;
    return r > 0 ? r / (f->syy + 1e-12) : 0.0;
}
static double fpred_mouse_gain(const fpred_slot *p, unsigned axis) {
    return p->gain[axis]; /* X4's rule (fpred_slot_init), or what the steps showed instead (fpred_learn) */
}
static double fpred_pitch_limit(const fpred_slot *p) {
    const double l = p->pitch_max > FPRED_PITCH_FLOOR ? p->pitch_max : FPRED_PITCH_FLOOR;
    return l < FPRED_PITCH_CAP ? l : FPRED_PITCH_CAP;
}
static void fpred_features(int axis, const fpred_in *in, double *x) {
    memset(x, 0, FPRED_FEATURES * sizeof(double));
    if (!axis) {
        x[0] = in->fwd > 0;
        x[1] = in->fwd < 0;
        x[3] = in->run && in->fwd > 0;
        x[6] = in->strafe != 0;
    } else {
        x[2] = 1;
        x[6] = in->fwd != 0;
    }
    x[4] = in->slow;
    x[5] = in->crouch;
}
static double fpred_speed(const fpred_slot *p, int axis, const fpred_in *in) {
    double x[FPRED_FEATURES], y = 0;
    fpred_features(axis, in, x);
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        y += p->theta[i] * x[i];
    }
    return exp(y > 3.5 ? 3.5 : y < -6 ? -6 : y);
}
/* One steady sample of an axis's speed (log), recursive least squares. */
static void fpred_speed_fit(fpred_slot *p, int axis, const fpred_in *in, double y) {
    double x[FPRED_FEATURES], px[FPRED_FEATURES], d = FPRED_SPEED_FORGET, e = y, trace = 0;
    fpred_features(axis, in, x);
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        px[i] = 0;
        for (unsigned j = 0; j < FPRED_FEATURES; j++) {
            px[i] += p->P[i * FPRED_FEATURES + j] * x[j];
        }
        d += x[i] * px[i];
        e -= p->theta[i] * x[i];
    }
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        p->theta[i] += px[i] / d * e;
    }
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        for (unsigned j = 0; j < FPRED_FEATURES; j++) {
            double *q = &p->P[i * FPRED_FEATURES + j];
            *q = (*q - px[i] * px[j] / d) / FPRED_SPEED_FORGET;
        }
    }
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        trace += p->P[i * FPRED_FEATURES + i];
    }
    if (trace > 1e4) {
        for (unsigned i = 0; i < FPRED_FEATURES * FPRED_FEATURES; i++) {
            p->P[i] *= 1e4 / trace;
        }
    }
    for (unsigned i = 0; i < FPRED_FEATURES; i++) {
        if (x[i] != 0) {
            ++p->used[i];
        }
    }
}
static void fpred_desired(const fpred_slot *p, const fpred_in *in, const double *h, const double *rt,
                          double *out) {
    const double f = in->fwd != 0 ? (p->sign[0] < 0 ? -1.0 : 1.0) * in->fwd * fpred_speed(p, 0, in) : 0.0,
                 s = in->strafe != 0 ? (p->sign[1] < 0 ? -1.0 : 1.0) * in->strafe * fpred_speed(p, 1, in)
                                     : 0.0;
    for (unsigned i = 0; i < 3; i++) {
        out[i] = f * h[i] + s * rt[i];
    }
}
static double fpred_response(void) {
    const double k = FPRED_RESPONSE * gate_tick_dt();
    return k < 1.0 ? k : 1.0;
}
static void fpred_respond(const double *target, double *v) {
    const double k = fpred_response();
    for (unsigned i = 0; i < 3; i++) {
        v[i] += (target[i] - v[i]) * k;
    }
}
/* A turn key's response table: the mean at tick k (a running mean over the last 50), and its value at k once
 * seen twice (past the table its last tick; a tick not seen yet has none: a press longer than any before it
 * goes on as the fit). */
static void fpred_resp_add(double *mean, double *count, unsigned k, double y) {
    if (k >= FPRED_RESP || !isfinite(y)) {
        return;
    }
    count[k] += 1.0;
    mean[k] += (y - mean[k]) / (count[k] < 50.0 ? count[k] : 50.0);
}
static int fpred_resp_at(const double *mean, const double *count, unsigned k, double *out) {
    if (k >= FPRED_RESP) {
        k = FPRED_RESP - 1;
    }
    if (count[k] < 2.0) {
        return 0;
    }
    *out = mean[k];
    return 1;
}
/* The turn and look keys' rate at the next tick (input u): X4's own response as learned, tick by tick from
 * the press (its acceleration however short the press) and from the release; before that the steady fit with
 * its envelope. */
static double fpred_rate_step(const fpred_slot *p, unsigned axis, fpred_state *s, double u) {
    const double rate = s->rate[axis];
    double g;
    if (u != 0) {
        if (u == s->u_prev[axis]) {
            if (s->age[axis] < 1000u) {
                ++s->age[axis];
            }
        } else {
            s->age[axis] = 0;
        }
        s->u_prev[axis] = u;
        if (fpred_resp_at(p->turn_on[axis], p->turn_on_n[axis], s->age[axis], &g)) {
            return g * u;
        }
    } else {
        if (s->u_prev[axis] != 0) {
            s->rel_rate[axis] = rate;
            s->rel_age[axis] = 0;
            s->u_prev[axis] = 0;
        } else if (s->rel_age[axis] < 1000u) {
            ++s->rel_age[axis];
        }
        if (s->rel_age[axis] >= FPRED_RESP) {
            return 0.0;
        }
        if (p->turn_off_n[axis][0] >=
            2.0) { /* learned: along the deceleration (past its learned ticks on at its last slope) */
            const unsigned k = s->rel_age[axis];
            unsigned j = k;
            while (j && p->turn_off_n[axis][j] < 2.0) {
                --j;
            }
            double gone = p->turn_off[axis][j];
            if (j < k) {
                double slope = j ? p->turn_off[axis][j] - p->turn_off[axis][j - 1] : p->turn_off[axis][0];
                if (slope <= 1e-3) {
                    slope = fabs(s->rel_rate[axis]);
                }
                gone += (double)(k - j) * slope;
            }
            const double left = fabs(s->rel_rate[axis]) - gone;
            return left > 0 ? (s->rel_rate[axis] > 0 ? left : -left) : 0.0;
        }
    }
    if (p->rate[axis].moved < 3) {
        return u != 0 ? rate : 0.0; /* no fit yet: a held key keeps the rate seen */
    }
    double d = fpred_fit_gain(&p->rate[axis]) * u - rate;
    const double limit = p->rate_acc[axis] * gate_tick_dt();
    if (limit > 0 && fabs(d) > limit) {
        d = d > 0 ? limit : -limit;
    }
    return rate + d;
}
/* One update of the walk (d7f8d0): the look, then the motion in the new heading. */
static void fpred_tick_model(const fpred_slot *p, const fpred_in *in, const double *u, fpred_state *s,
                             double *turn) {
    const double dt = gate_tick_dt();
    {
        const double r0 = fpred_rate_step(p, 0, s, in->turn), r1 = fpred_rate_step(p, 1, s, in->look);
        s->rate[0] = r0;
        s->rate[1] = r1;
    }
    const double dpsi = fpred_mouse_gain(p, 0) * in->mouse[0] + s->rate[0] * dt,
                 dtheta = fpred_mouse_gain(p, 1) * in->mouse[1] + s->rate[1] * dt;
    if (turn) {
        turn[0] = dpsi;
        turn[1] = 0;
    }
    if (dpsi != 0) {
        fpred_turn_rows(&s->pose, u, dpsi);
    }
    if (dtheta != 0) {
        const double theta = fpred_pitch(&s->pose, u), limit = fpred_pitch_limit(p);
        double next = theta + dtheta;
        if (next > limit) {
            next = limit;
        }
        if (next < -limit) {
            next = -limit;
        }
        if (fabs(next) <= limit || fabs(next) < fabs(theta)) {
            if (turn) {
                turn[1] = next - theta;
            }
            fpred_pitch_by(&s->pose, u, next - theta);
        }
    }
    predict_orthonormalize(s->pose.r);
    double h[3], rt[3], target[3];
    if (fpred_axes(&s->pose, u, h, rt)) {
        fpred_desired(p, in, h, rt, target);
        fpred_respond(target, s->v);
    }
    const double along = p->slope ? fpred_dot(s->v, p->grad) : 0.0;
    for (unsigned i = 0; i < 3; i++) {
        s->pose.t[i] += (s->v[i] + along * u[i]) * dt;
    }
}
static int fpred_same_motion(const fpred_in *a, const fpred_in *b) {
    return a->fwd == b->fwd && a->strafe == b->strafe && a->run == b->run && a->slow == b->slow &&
           a->crouch == b->crouch;
}
/* What the step n-1 -> n teaches: the mouse gains per lag, the lag, the key rates, the speeds, the
 * response. */
static void fpred_learn(fpred_slot *p, const rdisp_xf *was, const rdisp_xf *now, uint64_t n,
                        const double *u) {
    const double dt = gate_tick_dt(), dpsi = fpred_yaw(was, now, u), theta0 = fpred_pitch(was, u),
                 theta1 = fpred_pitch(now, u), dtheta = theta1 - theta0;
    const double edge = p->pitch_max > 0.9 ? p->pitch_max - 0.005 : 10.0;
    const int pitch_free = fabs(theta0) < edge && fabs(theta1) < edge;
    p->dpsi = dpsi;
    if (fabs(theta1) > p->pitch_max) {
        p->pitch_max = fabs(theta1);
    }
    for (unsigned lag = 0; lag < FPRED_LAGS; lag++) {
        const fpred_in *in = n > lag + FPRED_STEADY ? fpred_in_at(p, n - lag) : NULL;
        int keys = !in;
        for (unsigned j = 0; !keys && j < fpred_quiet_ticks(); j++) {
            const fpred_in *q = n > lag + j ? fpred_in_at(p, n - lag - j) : NULL;
            keys = !q || q->turn != 0 || q->look != 0;
        }
        if (keys) {
            continue;
        }
        fpred_fit_add(&p->mouse[0][lag], in->mouse[0], dpsi);
        if (pitch_free) {
            fpred_fit_add(&p->mouse[1][lag], in->mouse[1], dtheta);
        }
    }
    { /* the lag: the one whose fit leaves least unexplained, switched only for half the rest */
        double best = -1, current = 0;
        unsigned at = p->lag;
        int ok = 1;
        for (unsigned lag = 0; lag < FPRED_LAGS && ok; lag++) {
            const fpred_fit *a = &p->mouse[0][lag], *b = &p->mouse[1][lag];
            if (a->moved < 10) {
                ok = 0;
                break;
            }
            const double r = fpred_fit_unexplained(a) + (b->moved >= 10 ? fpred_fit_unexplained(b) : 0.0);
            if (lag == p->lag) {
                current = r;
            }
            if (best < 0 || r < best) {
                best = r;
                at = lag;
            }
        }
        if (ok && at != p->lag && best < 0.5 * current) {
            p->lag = at;
            ++fpred_lag_switches;
            ++p->epoch;
            memset(&p->err_p, 0, sizeof(p->err_p));
            memset(&p->err_a, 0, sizeof(p->err_a));
            memset(p->pend, 0, sizeof(p->pend));
            p->ready_p = p->ready_a = 0;
        }
    }
    /* The gain is X4's rule; ten moved steps that a gain explains set it (and it stays through any rest: the
     * fit forgets). */
    for (unsigned axis = 0; axis < 2; axis++) {
        const fpred_fit *f = &p->mouse[axis][p->lag];
        if (f->moved >= 10 && fpred_fit_unexplained(f) < 0.1) {
            p->gain[axis] = fpred_fit_gain(f);
        }
    }
    const fpred_in *in = n > p->lag ? fpred_in_at(p, n - p->lag) : NULL;
    if (!in) {
        return;
    }
    for (unsigned axis = 0; axis < 2;
         axis++) { /* the turn and look keys / stick (the mouse's part taken off once it is fitted) */
        const double u_ = axis ? in->look : in->turn,
                     rate = ((axis ? dtheta : dpsi) - fpred_mouse_gain(p, axis) * in->mouse[axis]) / dt;
        const int clean =
                (in->mouse[axis] == 0 || p->mouse[axis][p->lag].moved >= 10) && (axis == 0 || pitch_free);
        int steady =
                    clean && p->rate_last_valid && fabs(rate - p->rate_last[axis]) < 0.03 * fabs(rate) + 0.01,
            changed = 0;
        for (unsigned j = 1; j <= FPRED_STEADY; j++) {
            const fpred_in *q = n > p->lag + j ? fpred_in_at(p, n - p->lag - j) : NULL;
            if (!q) {
                steady = 0;
                continue;
            }
            if ((axis ? q->look : q->turn) != u_) {
                steady = 0;
                if (j <= 3) {
                    changed = 1;
                }
            }
        }
        if (u_ != 0 && steady) {
            fpred_fit_add(&p->rate[axis], u_, rate);
        }
        if (p->rate_last_valid && changed &&
            clean) { /* the envelope: up at once, down only with changes near it */
            const double a = fabs(rate - p->rate_last[axis]) / dt;
            double *acc = &p->rate_acc[axis];
            if (a > *acc) {
                *acc = a;
            } else if (a > 0.8 * *acc) {
                *acc += 0.05 * (a - *acc);
            }
        }
        /* The response tick by tick (X4's key turns on foot are short presses that never settle): from a
         * press that began at rest (eight ticks without the key before it), the rate per unit of input at its
         * tick; after the release, how much of the released rate is gone. */
        if (clean && u_ != 0) {
            unsigned age = 0;
            int rest = 0;
            for (;;) {
                const fpred_in *q = n > p->lag + age + 1 ? fpred_in_at(p, n - p->lag - age - 1) : NULL;
                if (!q) {
                    break;
                }
                if ((axis ? q->look : q->turn) != u_) {
                    rest = 1;
                    for (unsigned j = 1; j <= 8 && rest; j++) {
                        const fpred_in *b =
                                n > p->lag + age + j ? fpred_in_at(p, n - p->lag - age - j) : NULL;
                        rest = b && (axis ? b->look : b->turn) == 0;
                    }
                    break;
                }
                if (++age >= FPRED_RESP) {
                    break;
                }
            }
            if (rest) {
                fpred_resp_add(p->turn_on[axis], p->turn_on_n[axis], age, rate / u_);
            }
        } else if (clean) {
            unsigned since = 0;
            double was = 0;
            for (;;) {
                const fpred_in *q = n > p->lag + since + 1 ? fpred_in_at(p, n - p->lag - since - 1) : NULL;
                if (!q) {
                    break;
                }
                was = axis ? q->look : q->turn;
                if (was != 0 || ++since >= FPRED_RESP) {
                    break;
                }
            }
            if (was != 0 && since == 0) {
                p->rel_rate[axis] = p->rate_last_valid ? p->rate_last[axis] : 0.0;
            }
            if (was != 0 && fabs(p->rel_rate[axis]) >
                                    0.3) { /* while it still turns (once stopped the rest says nothing) */
                const double sign = p->rel_rate[axis] > 0 ? 1.0 : -1.0;
                if (sign * rate > 0.02) {
                    fpred_resp_add(p->turn_off[axis], p->turn_off_n[axis], since,
                                   fabs(p->rel_rate[axis]) - sign * rate);
                }
            }
        }
        p->rate_last[axis] = rate;
    }
    p->rate_last_valid = 1;
    double h[3], rt[3], vh[3], vh_prev[3];
    if (!fpred_axes(now, u, h, rt)) {
        return;
    }
    for (unsigned i = 0; i < 3; i++) {
        vh[i] = p->v[i] - fpred_dot(p->v, u) * u[i];
        vh_prev[i] = p->v_prev[i] - fpred_dot(p->v_prev, u) * u[i];
    }
    int steady = p->have_v_prev && fabs(dpsi) < 0.05 && !p->guard &&
                 (!p->wall_at || n > p->wall_at + FPRED_STEADY);
    for (unsigned j = 1; steady && j <= FPRED_STEADY; j++) {
        const fpred_in *q = n > p->lag + j ? fpred_in_at(p, n - p->lag - j) : NULL;
        steady = q && fpred_same_motion(q, in);
    }
    if (steady) {
        const double dv = fpred_distance(vh, vh_prev), speed = sqrt(fpred_dot(vh, vh));
        if (dv < 0.03 * speed + 0.02) {
            if (in->fwd != 0) {
                const double c = fpred_dot(vh, h);
                if (fabs(c) > 0.05) {
                    fpred_speed_fit(p, 0, in, log(fabs(c) / fabs(in->fwd)));
                    p->sign[0] += (c * in->fwd > 0 ? 1.0 : -1.0);
                }
            }
            if (in->strafe != 0) {
                const double c = fpred_dot(vh, rt);
                if (fabs(c) > 0.05) {
                    fpred_speed_fit(p, 1, in, log(fabs(c) / fabs(in->strafe)));
                    p->sign[1] += (c * in->strafe > 0 ? 1.0 : -1.0);
                }
            }
            for (unsigned i = 0; i < 2; i++) {
                p->sign[i] = p->sign[i] > 50 ? 50 : p->sign[i] < -50 ? -50 : p->sign[i];
            }
        }
    }
}
/* ---- Checks and readiness ---- */

static void fpred_err_add(fpred_err *e, double model, double hold) {
    const double a = e->n < 1.0 / FPRED_ERR_ALPHA ? 1.0 / (e->n + 1.0) : FPRED_ERR_ALPHA;
    e->model += a * (model - e->model);
    e->hold += a * (hold - e->hold);
    e->n += 1.0;
}
static int fpred_ready(const fpred_err *e, int was, double floor) {
    return e->n < FPRED_READY_N
                   ? was
                   : e->model <=
                             (was ? 0.8 : 0.6) * e->hold +
                                     floor; /* too few yet: as it was (ready from the start, X4's rules) */
}
/* The path that ends at n: its error against holding the camera, counted for readiness FPRED_COMMIT ticks
 * later unless a guard came in the meantime or at most FPRED_STUCK_TICKS + 1 before it: a wall's or a carry's
 * error is not the walk's. */
static void fpred_check_due(fpred_slot *p, uint64_t n, const rdisp_xf *now) {
    fpred_check *c = &p->checks[n % FPRED_CHECKS];
    if (c->due != n || c->epoch != p->epoch) {
        return;
    }
    c->due = 0;
    const double em = fpred_distance(c->model.t, now->t), eh = fpred_distance(c->hold.t, now->t),
                 am = predict_angle(c->model.r, now->r), ah = predict_angle(c->hold.r, now->r);
    p->now_m = em;
    p->now_rad = am;
    const unsigned k = (unsigned)(n % FPRED_PEND);
    p->pend[k].at = n;
    p->pend[k].guarded = p->guard > 0;
    p->pend[k].em = em;
    p->pend[k].eh = eh;
    p->pend[k].am = am;
    p->pend[k].ah = ah;
}
static void fpred_commit(fpred_slot *p, uint64_t n) {
    if (n <= FPRED_COMMIT) {
        return;
    }
    const uint64_t at = n - FPRED_COMMIT;
    const unsigned k = (unsigned)(at % FPRED_PEND);
    if (p->pend[k].at != at) {
        return;
    }
    p->pend[k].at = 0;
    if (p->pend[k].guarded || (p->guard_at && p->guard_at + FPRED_STUCK_TICKS + 1 >= at)) {
        return; /* a guard since at-4 */
    }
    const double em = p->pend[k].em, am = p->pend[k].am;
    fpred_err_add(&p->err_p, em, p->pend[k].eh);
    fpred_err_add(&p->err_a, am, p->pend[k].ah);
    p->ready_p = fpred_ready(&p->err_p, p->ready_p, 0.002);
    p->ready_a = fpred_ready(&p->err_a, p->ready_a,
                             2e-4); /* from the first steps on foot: the mouse's rule is X4's */
    ++fpred_checked;
    fpred_err_m_sum += em;
    fpred_err_rad_sum += am;
    if (em > fpred_err_m_max) {
        fpred_err_m_max = em;
    }
    if (am > fpred_err_rad_max) {
        fpred_err_rad_max = am;
    }
}
static void fpred_reset(fpred_slot *p, unsigned why) {
    memset(&p->spread, 0, sizeof(p->spread));
    ++fpred_resets[why];
    ++p->epoch;
    p->path_valid = 0;
    p->lead = 0;
    memset(p->cp, 0, sizeof(p->cp));
    memset(p->cr, 0, sizeof(p->cr));
    p->have_v = p->have_v_prev = p->have_motion = p->slope = p->have_want = p->stuck = 0;
    p->v_un = 0;
    p->rate_last_valid = 0;
    memset(p->grad, 0, sizeof(p->grad));
}
