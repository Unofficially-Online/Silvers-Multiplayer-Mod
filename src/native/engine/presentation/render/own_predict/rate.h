/* Own predict, part: the rate model and the feel rules, the predicted runs and their scores, the
 * future commands and the mouse sums of the solver join. */

/* ---- The rate model ---- */

/* gate.own_predict_feel: native_gate_own_predict_stop / _turns / _zones / _smooth / _ramp / _suit */
static int opred_stop_rule = 1, opred_turns_rule = 1, opred_zones_rule = 1, opred_smooth_rule = 1,
           opred_ramp_rule = 1;
static int opred_feel(int stop, int turns, int zones, int smooth,
                      int ramp) { /* before gate.own_predict; afterwards the same values only */
    if ((stop != 0 && stop != 1) || (turns != 0 && turns != 1) || (zones != 0 && zones != 1) ||
        (smooth != 0 && smooth != 1) || (ramp != 0 && ramp != 1)) {
        return 0;
    }
    if (opred_armed) {
        return opred_stop_rule == stop && opred_turns_rule == turns && opred_zones_rule == zones &&
               opred_smooth_rule == smooth && opred_ramp_rule == ramp;
    }
    opred_stop_rule = stop;
    opred_turns_rule = turns;
    opred_zones_rule = zones;
    opred_smooth_rule = smooth;
    opred_ramp_rule = ramp;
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
#include "presentation/render/own_predict/rate_paths.h"

static int opred_suit_mode = OPRED_SUIT_LEAD;
static const char *const opred_suit_names[OPRED_SUIT_MODES] = {"lead", "off", "refit"};
static int opred_suit_set(int mode) {   /* before gate.own_predict; afterwards the same value only */
    if (mode < 0 || mode >= OPRED_SUIT_MODES) {
        return 0;
    }
    if (opred_armed) {
        return opred_suit_mode == mode;
    }
    opred_suit_mode = mode;
    return 1;
}
static void opred_suit_change(opred_slot *p, unsigned suit) {
    p->suit = suit;
    ++p->suit_swaps;
    if (opred_suit_mode != OPRED_SUIT_REFIT) {
        return;
    }
    opred_models was;
    was.cmd = p->cmd;
    memcpy(was.axis, p->axis, sizeof(was.axis));
    memcpy(was.rate, p->rate, sizeof(was.rate));
    was.valid = 1;
    if (p->other.valid) {
        p->cmd = p->other.cmd;
        memcpy(p->axis, p->other.axis, sizeof(p->axis));
        memcpy(p->rate, p->other.rate, sizeof(p->rate));
    } else {
        opred_command_reset(&p->cmd);
        for (unsigned a = 0; a < OPRED_AXES; a++) {
            opred_axis_reset(&p->axis[a]);
            opred_rate_reset(&p->rate[a]);
        }
    }
    p->other = was;
}
