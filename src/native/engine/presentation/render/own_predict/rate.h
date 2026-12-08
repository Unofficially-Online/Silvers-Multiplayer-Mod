/* Own predict, part: the rate model and the feel rules, the predicted runs and their scores, the
 * future commands and the mouse sums of the solver join. */

/* ---- The rate model ---- */

#define OPRED_RATE_STEADY 3u /* ticks the controls are held for a steady sample */
/* ... and the rate moves less than this fraction (or twice the noise) in each of the last two ticks */
#define OPRED_RATE_STILL 0.01
#define OPRED_RATE_SCORE 0.01 /* the h-step error means: about 100 predictions */
#define OPRED_RATE_P0 100.0
#define OPRED_TOLD_RATE 0.02 /* rad/s: ... the rate changed by this over the horizon */
/* rad: a prediction tells the turn models apart when they differ by this, or ... */
#define OPRED_TOLD_ANGLE 0.002
/* gate.own_predict_feel: native_gate_own_predict_stop / _turns / _zones / _smooth */
static int opred_stop_rule = 1, opred_turns_rule = 1, opred_zones_rule = 1, opred_smooth_rule = 1;
static int opred_feel(int stop, int turns, int zones,
                      int smooth) { /* before gate.own_predict; afterwards the same values only */
    if ((stop != 0 && stop != 1) || (turns != 0 && turns != 1) || (zones != 0 && zones != 1) ||
        (smooth != 0 && smooth != 1)) {
        return 0;
    }
    if (opred_armed) {
        return opred_stop_rule == stop && opred_turns_rule == turns && opred_zones_rule == zones &&
               opred_smooth_rule == smooth;
    }
    opred_stop_rule = stop;
    opred_turns_rule = turns;
    opred_zones_rule = zones;
    opred_smooth_rule = smooth;
    return 1;
}
static void opred_rate_reset(opred_rate *r) {
    memset(r, 0, sizeof(*r));
    opred_rls_init(r->PG, OPRED_CHANNELS + 1);
    opred_rls_init(r->Pw, 2);
    for (unsigned i = 0; i < (OPRED_CHANNELS + 1) * (OPRED_CHANNELS + 1); i++) {
        r->PG[i] *= OPRED_RATE_P0 / OPRED_P0;
    }
    for (unsigned i = 0; i < 4; i++) {
        r->Pw[i] *= 10.0 / OPRED_P0;
    }
    r->w[0] = 0.5;
    r->w[1] = 0.3;
}
static double opred_rate_target(const opred_rate *r, const double u[OPRED_CHANNELS]) {
    double t = r->G[OPRED_CHANNELS];
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        t += r->G[c] * u[c];
    }
    return t;
}
static int opred_rate_ready(const opred_rate *r) {
    return r->steady >= OPRED_READY && r->fitted >= OPRED_READY;
}
/* Drawn by the rate model: ready, scored on enough predictions, and better over the horizon than the axis
 * model and than constant velocity (never knowingly worse than what was drawn before). */
static int opred_rate_use(const opred_rate *r) {
    const double *err = r->ap ? r->ap_err : r->err;
    return opred_rate_ready(r) && (r->ap ? r->ap_checks : r->checks) >= OPRED_READY && err[1] < err[0] &&
           err[1] < OPRED_BETTER * err[2];
}
/* One step: the next rate from (v, dv) under u; *dv becomes this step's change. */
static double opred_rate_step(const opred_rate *r, double v, double *dv, const double u[OPRED_CHANNELS]) {
    double d = r->w[0] * *dv + r->w[1] * (opred_rate_target(r, u) - v);
    const double up = r->envelope[0] > 0 ? r->envelope[0] : r->envelope[1],
                 down = r->envelope[1] > 0 ? r->envelope[1] : r->envelope[0];
    if (up > 0 && d > up) {
        d = up;
    }
    if (down > 0 && d < -down) {
        d = -down;
    }
    *dv = d;
    return v + d;
}
/* One authoritative tick: the rates v2 = v(t-2), v1, v0 = v(t) and the channels u2 = u(t-2), u1, u0 = u(t).
 * */
static void opred_rate_learn(opred_rate *r, unsigned axis, double v2, double v1, double v0,
                             const double u2[OPRED_CHANNELS], const double u1[OPRED_CHANNELS],
                             const double u0[OPRED_CHANNELS]) {
    const double noise = opred_noise(axis), dv = v0 - v1, dvp = v1 - v2;
    if (!isfinite(dv) || !isfinite(dvp)) {
        return;
    }
    double *side = &r->envelope[dv < 0];
    r->envelope[0] *= OPRED_ENVELOPE_DECAY;
    r->envelope[1] *= OPRED_ENVELOPE_DECAY;
    if (fabs(dv) > *side) {
        *side = r->fitted < OPRED_READY                    ? fabs(dv)
                : fabs(dv) < OPRED_ENVELOPE_GROWTH * *side ? fabs(dv)
                                                           : OPRED_ENVELOPE_GROWTH * *side;
    }
    int held = 1;
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (fabs(u0[c] - u1[c]) > 1e-6 || fabs(u1[c] - u2[c]) > 1e-6) {
            held = 0;
        }
    }
    const double still = fmax(2.0 * noise, OPRED_RATE_STILL * fabs(v0));
    double x[OPRED_CHANNELS + 1], k[OPRED_CHANNELS + 1];
    if (held && fabs(dv) < still && fabs(dvp) < still) {
        memcpy(x, u0, OPRED_CHANNELS * sizeof(double));
        x[OPRED_CHANNELS] = 1.0;
        const double e = v0 - opred_rate_target(r, u0);
        if (isfinite(e) && opred_rls_gain(r->PG, OPRED_CHANNELS + 1, x, k)) {
            for (unsigned i = 0; i <= OPRED_CHANNELS; i++) {
                r->G[i] += k[i] * e;
            }
            ++r->steady;
        }
    }
    if (r->steady < OPRED_READY) {
        return;
    }
    const double e = opred_rate_target(r, u0) - v1;
    const int saturated = *side > noise && fabs(dv) >= OPRED_SATURATED * *side;
    if (saturated || !(fabs(e) > noise || fabs(dvp) > noise)) {
        return;
    }
    x[0] = dvp;
    x[1] = e;
    const double residual = dv - r->w[0] * dvp - r->w[1] * e;
    if (isfinite(residual) && opred_rls_gain(r->Pw, 2, x, k)) {
        r->w[0] += k[0] * residual;
        r->w[1] += k[1] * residual;
        ++r->fitted;
    }
}
/* One step of every axis on a path: constant velocity, the axis models (where ready), the rate models (where
 * ready), or the chosen one per axis (the rate model where opred_rate_use, else the axis model where ready).
 * dv carries each axis's last change (the rate model's state). */
static void opred_path_step(const opred_slot *p, int path, double v[OPRED_AXES], double dv[OPRED_AXES],
                            const double u[OPRED_CHANNELS], uint64_t *nonfinite) {
    if (path == OPRED_PATH_DEAD) {
        return;
    }
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        const int rate = path == OPRED_PATH_RATE     ? opred_rate_ready(&p->rate[i])
                         : path == OPRED_PATH_CHOSEN ? opred_rate_use(&p->rate[i])
                                                     : 0;
        double next = v[i], d = dv[i];
        if (rate) {
            next = opred_rate_step(&p->rate[i], v[i], &d, u);
        } else if (opred_axis_ready(&p->axis[i])) {
            next = opred_axis_predict(&p->axis[i], v[i], u);
            d = next - v[i];
        }
        if (!isfinite(next) || !isfinite(d)) {
            if (nonfinite) {
                ++*nonfinite;
            }
            continue;
        }
        v[i] = next;
        dv[i] = d;
    }
}
/* steps (>= 0, fractional) from (pose, v, dv): step k applies u[k] (the last one repeats); a partial step
 * moves a fraction of the velocity change and of dt. disp (optional): the displacement per axis (the rates
 * times the time). Step k is the session's step opred_run_from+1+k (0: every step as long as now), as long as
 * that one will be (gate_tick_dt_at). */
static uint64_t opred_run_from;
static void opred_run(const opred_slot *p, int path, const predict_pose *base, const double v0[OPRED_AXES],
                      const double dv0[OPRED_AXES], const double (*u)[OPRED_CHANNELS], unsigned count,
                      double steps, predict_pose *out, double v_out[OPRED_AXES], double dv_out[OPRED_AXES],
                      double disp[OPRED_AXES], uint64_t *nonfinite) {
    double v[OPRED_AXES], dv[OPRED_AXES];
    *out = *base;
    memcpy(v, v0, sizeof(v));
    if (dv0) {
        memcpy(dv, dv0, sizeof(dv));
    } else {
        memset(dv, 0, sizeof(dv));
    }
    if (disp) {
        memset(disp, 0, OPRED_AXES * sizeof(double));
    }
    for (unsigned k = 0; steps > 1e-9 && k < OPRED_HORIZON_MAX + 2; k++) {
        double f = steps >= 1.0 ? 1.0 : steps, next[OPRED_AXES], d[OPRED_AXES];
        memcpy(next, v, sizeof(next));
        memcpy(d, dv, sizeof(d));
        const double dt = opred_run_from ? gate_tick_dt_at(opred_run_from + 1u + k) : PREDICT_DT;
        if (count) {
            opred_path_step(p, path, next, d, u[k < count ? k : count - 1], nonfinite);
        }
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            v[i] += f * (next[i] - v[i]);
            dv[i] = d[i];
            if (disp) {
                disp[i] += v[i] * f * dt;
            }
        }
        predict_advance(out, v, f * dt);
        steps -= f;
    }
    if (v_out) {
        memcpy(v_out, v, sizeof(v));
    }
    if (dv_out) {
        memcpy(dv_out, dv, sizeof(dv));
    }
}
/* The h-step scores: when the tick a prediction was made for arrives, each candidate's displacement per axis
 * against the simulated one (the rates of the h ticks since, all authoritative). */
static void opred_rate_score(opred_slot *p, const opred_entry *now) {
    if (!now->disp_valid || !now->predicted || now->made + opred_horizon != now->tick) {
        return;
    }
    double actual[OPRED_AXES] = {0};
    for (uint64_t t = now->made + 1; t <= now->tick; t++) {
        const opred_entry *e = &p->ring[t % OPRED_RING];
        if (e->tick != t || !e->rates_valid) {
            return;
        }
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            actual[i] += e->rates[i] * PREDICT_DT;
        }
    }
    const opred_entry *made = &p->ring[now->made % OPRED_RING];
    if (opred_turns_rule &&
        (made->tick != now->made || !made->rates_valid || made->autopilot != now->autopilot)) {
        return;
    }
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        opred_rate *r = &p->rate[i];
        const int ap = opred_turns_rule && now->autopilot;
        double *err = ap ? r->ap_err : r->err;
        if (opred_turns_rule && !ap && i >= 3) {
            const double a = now->disp[0][i], b = now->disp[1][i], c = now->disp[2][i],
                         spread = fmax(a, fmax(b, c)) - fmin(a, fmin(b, c));
            if (!(spread > OPRED_TOLD_ANGLE) && !(fabs(now->rates[i] - made->rates[i]) > OPRED_TOLD_RATE)) {
                continue;
            }
        }
        for (unsigned k = 0; k < 3; k++) {
            const double d = now->disp[k][i] - actual[i];
            if (isfinite(d)) {
                err[k] += OPRED_RATE_SCORE * (d * d - err[k]);
            }
        }
        ++*(ap ? &r->ap_checks : &r->checks);
    }
}
/* The commands of the next h steps (u[k] applies at tick+1+k) and how many records were missing. */
static unsigned opred_future(opred_slot *p, unsigned slot, uint64_t tick, unsigned h,
                             const double u_now[OPRED_CHANNELS], double (*u)[OPRED_CHANNELS]) {
    opred_held held = p->held;
    double phi[OPRED_FEATURES], prev[OPRED_CHANNELS], throttle[OPRED_HORIZON_MAX];
    unsigned missing = 0;
    const unsigned throttles = p->own && opred_throttle_path && h <= OPRED_HORIZON_MAX
                                       ? opred_throttle_path(slot, tick, h, throttle)
                                       : 0;
    memcpy(prev, u_now, sizeof(prev));
    for (unsigned k = 0; k < h; k++) {
        pstk_record r;
        if (opred_record_pending(slot, p->own, tick + 1 + k, &r)) {
            opred_fold(&held, &r, NULL, NULL);
        } else {
            ++missing; /* held: the same controls, the same cursor */
        }
        opred_features(&held, phi);
        opred_command_step(&p->cmd, prev, phi, u[k]);
        if (k < throttles) {
            u[k][3] = throttle[k]; /* the smoothed throttle by the setpoint's own rules */
        }
        memcpy(prev, u[k], sizeof(prev));
    }
    return missing;
}

/* The turning channels of a later step, exactly, while only the mouse steers (for opred_solver_path). X4 adds
 * the mouse steering, the keys and the stick and cuts the sum at 1, so with the same keys and stick a channel
 * changes as the mouse does. The command model learns the same slowly. u keeps the model's answer when a
 * turning key or the stick changed, and for yaw and roll while the ship is rolled (the sums below come
 * first). */
static double opred_unit(double x) {
    return x < -1.0 ? -1.0 : x > 1.0 ? 1.0 : x;
}
/* What a key puts on a channel while held, at once and whole: yaw pitch roll, strafing x y. */
#define OPRED_KEYED 5u
static const unsigned opred_keyed[OPRED_KEYED] = {0u, 1u, 2u, 4u, 5u}; /* the channels */
static const struct {
    uint16_t id;
    signed char u[OPRED_KEYED];
} opred_keys[] = {{2, {-1, 0, 0, 0, 0}},    {3, {1, 0, 0, 0, 0}},      {4, {0, -1, 0, 0, 0}},
                  {5, {0, 1, 0, 0, 0}},     {0x12, {0, 0, 1, 0, 0}},   {0x13, {0, 0, -1, 0, 0}},
                  {6, {0, 0, 0, 0, -1}},    {7, {0, 0, 0, 0, 1}},      {8, {0, 0, 0, 1, 0}},
                  {9, {0, 0, 0, -1, 0}},    {0x70, {-1, -1, 0, 0, 0}}, {0x71, {1, -1, 0, 0, 0}},
                  {0x72, {-1, 1, 0, 0, 0}}, {0x73, {1, 1, 0, 0, 0}},   {0x74, {0, 0, 0, 1, -1}},
                  {0x75, {0, 0, 0, 1, 1}},  {0x76, {0, 0, 0, -1, -1}}, {0x77, {0, 0, 0, -1, 1}}};
/* The channels' sums: the mouse's share, the stick's (the ranges 1 2 3: yaw pitch roll) and the keys', cut at
 * 1. */
static void opred_sum(const opred_held *h, double sum[OPRED_KEYED]) {
    for (unsigned c = 0; c < OPRED_KEYED; c++) {
        sum[c] = c < 3 ? (double)h->cursor[c] + (double)h->range[c] : 0.0;
    }
    for (unsigned k = 0; k < sizeof(opred_keys) / sizeof(*opred_keys); k++) {
        const int at = opred_index(pstk_replay_states, OPRED_STATES, opred_keys[k].id);
        if (at >= 0 && h->state[at]) {
            for (unsigned c = 0; c < OPRED_KEYED; c++) {
                sum[c] += opred_keys[k].u[c];
            }
        }
    }
    for (unsigned c = 0; c < OPRED_KEYED; c++) {
        sum[c] = opred_unit(sum[c]);
    }
}
/* A channel is that sum, in the same step and without a curve: so in every step of os4 (4,389, three
 * channels). Asked of each step with the stick out or a key down; where it isn't so (another option of X4's),
 * they are left to the model until it is again. Bit 0: the turning channels, bit 1: strafing. */
static int opred_sums(const opred_held *now, const double u_now[OPRED_CHANNELS], unsigned *differs) {
    double sum[OPRED_KEYED];
    int same = 3, out = 0;
    opred_sum(now, sum);
    for (unsigned c = 0; c < OPRED_KEYED; c++) {
        const int bit = c < 3 ? 1 : 2;
        if (!(fabs(u_now[opred_keyed[c]] - sum[c]) < 2e-3)) {
            same &= ~bit;
        }
        if (fabs(sum[c] - (c < 3 ? (double)now->cursor[c] : 0.0)) > 0.02) {
            out |= bit;
        }
    }
    *differs = (*differs & ~(unsigned)out) | ((unsigned)(out & ~same));
    return same & ~(int)*differs;
}
static void opred_mouse(const opred_held *now, const double u_now[OPRED_CHANNELS], const opred_held *then,
                        int exact, double u[OPRED_CHANNELS]) {
    double sum[OPRED_KEYED];
    opred_sum(then, sum);
    for (unsigned c = 0; c < OPRED_KEYED; c++) {
        if (exact & (c < 3 ? 1 : 2)) {
            u[opred_keyed[c]] =
                    sum[c]; /* the channels are the sums at this step (opred_sums): so they will be */
        }
    }
    if (exact & 1) {
        return;
    }
    for (unsigned i = 0; i < OPRED_STATES; i++) {
        const unsigned id = pstk_replay_states[i];
        if (((id >= 2 && id <= 9) || id == 0x12 || id == 0x13 || (id >= 0x70 && id <= 0x77)) &&
            now->state[i] != then->state[i]) {
            return;
        }
    }
    for (unsigned i = 0; i < OPRED_RANGES; i++) {
        if (pstk_replay_ranges[i] >= 1 && pstk_replay_ranges[i] <= 3 && now->range[i] != then->range[i]) {
            return;
        }
    }
    const int rolled = fabs(u_now[2]) > 1e-4 || fabs((double)then->cursor[2]) > 1e-4;
    for (unsigned i = 0; i < 3; i++) {
        if (i == 1 || !rolled) {
            u[i] = opred_unit((double)then->cursor[i] + u_now[i] - opred_unit((double)now->cursor[i]));
        }
    }
}
