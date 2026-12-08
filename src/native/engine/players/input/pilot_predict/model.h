/* Pilot predict, part: the per-axis response model, fitted from the ship's own driven steps. */

static void predict_model_reset(predict_model *m) {
    memset(m, 0, sizeof(*m));
    for (unsigned i = 0; i < PREDICT_AXES; i++) {
        m->sign[i] = 1;
    }
}
static void predict_axis_reset(predict_model *m, unsigned i) {
    m->gain[i] = m->up[i] = m->down[i] = 0;
    m->samples[i] = 0;
}
/* Record -> the six raw Steering targets, in model axis order: linear x y z,
 * then angular solver axes 0 1 2 (pitch, yaw, roll). */
static void predict_targets(const pilot_record *r, const float limits[8], double out[PREDICT_AXES]) {
    for (unsigned i = 0; i < 3; i++) {
        out[i] = (double)pilot_target(r, limits, 1, i, NULL);
        out[3 + i] = (double)pilot_target(r, limits, 0, i, NULL);
    }
}
static double predict_noise(unsigned axis) {
    return axis < 3 ? PREDICT_LINEAR_NOISE : PREDICT_ANGULAR_NOISE;
}
/* One driven tick: v_prev -> v_now under target raw. A change near the limit estimate fits the limit (rise
 * fast, settle slowly); any other fits the gain (exponential mean). Implausible samples are not fitted. */
#define PREDICT_SATURATED 0.9
#define PREDICT_RISE 0.5
#define PREDICT_SETTLE 0.05
#define PREDICT_GAIN_ALPHA 0.05
static void predict_calibrate(predict_model *m, const double v_prev[PREDICT_AXES],
                              const double v_now[PREDICT_AXES], const double raw[PREDICT_AXES]) {
    for (unsigned i = 0; i < PREDICT_AXES; i++) {
        double dv = v_now[i] - v_prev[i], noise = predict_noise(i);
        if (!isfinite(dv) || !isfinite(raw[i]) || !isfinite(v_prev[i])) {
            ++m->refused[i];
            continue;
        }
        if (fabs(raw[i]) > noise && fabs(dv) > noise) {
            m->corr[i] += raw[i] * dv;
            int sign = m->corr[i] < 0 ? -1 : 1;
            if (sign != m->sign[i] && fabs(m->corr[i]) > noise * noise * PREDICT_MIN_SAMPLES) {
                m->sign[i] = sign;
                predict_axis_reset(m, i);
                ++m->flips;
            }
        }
        double e = m->sign[i] * raw[i] - v_prev[i];
        if (fabs(e) < 4.0 * noise) {
            continue; /* no information */
        }
        double ratio = dv / e;
        if (ratio <= 0 || ratio > PREDICT_OVERSHOOT) {
            ++m->refused[i];
            continue;
        } /* external force or another controller */
        double *limit = dv > 0 ? &m->up[i] : &m->down[i], change = fabs(dv);
        if (change >= PREDICT_SATURATED * *limit) {
            *limit = *limit == 0
                             ? change
                             : *limit + (change > *limit ? PREDICT_RISE : PREDICT_SETTLE) * (change - *limit);
        } else {
            m->gain[i] = m->gain[i] == 0 ? ratio : m->gain[i] + PREDICT_GAIN_ALPHA * (ratio - m->gain[i]);
        }
        ++m->samples[i];
    }
}
static int predict_axis_ready(const predict_model *m, unsigned i) {
    return m->samples[i] >= PREDICT_MIN_SAMPLES && (m->up[i] > 0 || m->down[i] > 0);
}
/* Without a gain sample the axis is limit-only (reaches the target when within
 * one step); an unseen direction borrows the other direction's limit. */
static void predict_step(const predict_model *m, double v[PREDICT_AXES], const double raw[PREDICT_AXES]) {
    for (unsigned i = 0; i < PREDICT_AXES; i++) {
        if (!predict_axis_ready(m, i)) {
            continue; /* constant velocity until fitted */
        }
        double gain = m->gain[i] > 0 ? m->gain[i] : 1.0, up = m->up[i] > 0 ? m->up[i] : m->down[i],
               down = m->down[i] > 0 ? m->down[i] : m->up[i];
        double dv = gain * (m->sign[i] * raw[i] - v[i]);
        if (dv > up) {
            dv = up;
        }
        if (dv < -down) {
            dv = -down;
        }
        v[i] += dv;
    }
}
/* h steps from (pose, v); raw[k] is the target of the k-th step. */
static void predict_run(const predict_model *m, const predict_pose *base, const double rates[PREDICT_AXES],
                        const double (*raw)[PREDICT_AXES], unsigned steps, predict_pose *out,
                        double out_rates[PREDICT_AXES]) {
    double v[PREDICT_AXES];
    *out = *base;
    memcpy(v, rates, sizeof(v));
    for (unsigned k = 0; k < steps; k++) {
        predict_step(m, v, raw[k]);
        predict_advance(out, v, PREDICT_DT);
    }
    if (out_rates) {
        memcpy(out_rates, v, sizeof(v));
    }
}
