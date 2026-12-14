/* Own predict, part: the response model, one per axis. */

/* ---- The response model ---- */

static double opred_noise(unsigned axis) {
    return axis < 3 ? PREDICT_LINEAR_NOISE : PREDICT_ANGULAR_NOISE;
}
static void opred_axis_reset(opred_axis *a) {
    memset(a, 0, sizeof(*a));
    opred_rls_init(a->P, OPRED_AXIS_DIM);
    a->w[0] = 1.0;
} /* prior: constant velocity */
static void opred_axis_input(double v_prev, const double u[OPRED_CHANNELS], double x[OPRED_AXIS_DIM]) {
    x[0] = v_prev;
    memcpy(x + 1, u, OPRED_CHANNELS * sizeof(double));
    x[OPRED_AXIS_DIM - 1] = 1.0;
}
static int opred_axis_ready(const opred_axis *a) {
    return a->samples >= OPRED_READY && a->err_model < OPRED_BETTER * a->err_hold;
}
/* The model's next velocity as a prediction uses it: a in [0,1], the change within the envelope. */
static double opred_axis_predict(const opred_axis *a, double v, const double u[OPRED_CHANNELS]) {
    double w[OPRED_AXIS_DIM], x[OPRED_AXIS_DIM];
    memcpy(w, a->w, sizeof(w));
    if (w[0] < 0) {
        w[0] = 0;
    }
    if (w[0] > 1) {
        w[0] = 1;
    }
    opred_axis_input(v, u, x);
    double next = opred_dot(w, x, OPRED_AXIS_DIM), up = a->envelope[0] > 0 ? a->envelope[0] : a->envelope[1],
           down = a->envelope[1] > 0 ? a->envelope[1] : a->envelope[0];
    if (!isfinite(next)) {
        return next;
    }
    if (up > 0 && next > v + OPRED_ENVELOPE_MARGIN * up) {
        next = v + OPRED_ENVELOPE_MARGIN * up;
    }
    if (down > 0 && next < v - OPRED_ENVELOPE_MARGIN * down) {
        next = v - OPRED_ENVELOPE_MARGIN * down;
    }
    return next;
}
static void opred_axis_learn(opred_axis *a, unsigned axis, double v_prev, const double u_prev[OPRED_CHANNELS],
                             const double u[OPRED_CHANNELS], double v_now) {
    double x[OPRED_AXIS_DIM], k[OPRED_AXIS_DIM];
    if (!isfinite(v_prev) || !isfinite(v_now)) {
        ++a->refused;
        return;
    }
    opred_axis_input(v_prev, u, x);
    /* e: the linear fit's residual; p: the error of the prediction as made (clamped), which decides
     * readiness. */
    double e = v_now - opred_dot(a->w, x, OPRED_AXIS_DIM), p = v_now - opred_axis_predict(a, v_prev, u),
           hold = v_now - v_prev, noise = opred_noise(axis);
    if (!isfinite(e) || !isfinite(p)) {
        ++a->refused;
        return;
    }
    /* An impulse the controls did not cause (once the model is in use): the controls held still this step,
     * the prediction error is far beyond the recent ones and leaves most of the change unexplained. A model
     * that keeps refusing (about three steps in a row) is the wrong one: it fits again. */
    int changed = 0;
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (fabs(u[c] - u_prev[c]) > 1e-6) {
            changed = 1;
        }
    }
    double scale = a->err_fast > a->err_model ? a->err_fast : a->err_model;
    if (scale < noise * noise) {
        scale = noise * noise;
    }
    int outlier = opred_axis_ready(a) && !changed && a->refusing < OPRED_REFUSING &&
                  p * p > OPRED_OUTLIER * scale && p * p > OPRED_UNEXPLAINED * hold * hold;
    a->refusing += OPRED_FAST * ((outlier ? 1.0 : 0.0) - a->refusing);
    if (outlier) {
        ++a->refused;
        return;
    }
    a->err_model += OPRED_SLOW * (p * p - a->err_model);
    a->err_hold += OPRED_SLOW * (hold * hold - a->err_hold);
    a->err_fast += OPRED_FAST * (p * p - a->err_fast);
    /* A change at the envelope is the acceleration limit: the linear fit leaves it to the clamp. */
    double *side = &a->envelope[hold < 0];
    int established = a->samples >= OPRED_READY && *side > noise,
        saturated = *side > noise && fabs(hold) >= OPRED_SATURATED * *side;
    /* The envelope follows the changes seen; once established it grows by half at most per step (one
     * impulse cannot open it). */
    double grown = established ? OPRED_ENVELOPE_GROWTH * *side : fabs(hold);
    a->envelope[0] *= OPRED_ENVELOPE_DECAY;
    a->envelope[1] *= OPRED_ENVELOPE_DECAY;
    if (fabs(hold) > *side) {
        *side = fabs(hold) < grown ? fabs(hold) : grown;
    }
    if (saturated) {
        ++a->saturated;
        return;
    }
    if (!opred_rls_gain(a->P, OPRED_AXIS_DIM, x, k)) {
        return;
    }
    for (unsigned i = 0; i < OPRED_AXIS_DIM; i++) {
        a->w[i] += k[i] * e;
    }
    ++a->samples;
}
/* One step of every axis: the model where ready (a in [0,1], the change within the envelope), else constant
 * velocity; model = 0 forces constant velocity (flight control off). The tests step the axis models alone
 * with it (the paths take opred_path_step). */
static __attribute__((unused)) void opred_axes_step(const opred_axis *axes, int model, double v[OPRED_AXES],
                                                    const double u[OPRED_CHANNELS], uint64_t *nonfinite) {
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        if (!model || !opred_axis_ready(&axes[i])) {
            continue;
        }
        double next = opred_axis_predict(&axes[i], v[i], u);
        if (!isfinite(next)) {
            if (nonfinite) {
                ++*nonfinite;
            }
            continue;
        }
        v[i] = next;
    }
}
