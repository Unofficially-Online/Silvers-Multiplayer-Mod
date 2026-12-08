/* Own throttle, part: small helpers (the thread's game time, clamp, sign) and the fits of the step
 * sizes. */

/* ---- Time and small helpers ---- */

/* The thread's game time, in the probe's frame. */
static double othr_now(void) {
    if (othr_now_override) {
        return othr_now_override;
    }
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    double now = 0;
    if (!slots || !slots[0] || !read_local((unsigned char *)slots[0] + 0x300, &now, 8) || !isfinite(now)) {
        return 0;
    }
    return now;
}
static double othr_clamp(double x, double lo, double hi) {
    return x < lo ? lo : x > hi ? hi : x;
}
static double othr_tick_dt(void) {
    return othr_dt > 0 ? othr_dt : PREDICT_DT;
}
static int othr_sign(double x) {
    return x > 0 ? 1 : x < 0 ? -1 : 0;
}

/* ---- The fits ---- */

static void othr_fit_reset(othr_fit *f, unsigned n) {
    memset(f, 0, sizeof(*f));
    for (unsigned i = 0; i < n; i++) {
        f->P[i * OTHR_DIM + i] = OTHR_P0;
    }
}
static double othr_fit_eval(const othr_fit *f, const double x[OTHR_DIM]) {
    return opred_dot(f->w, x, OTHR_DIM);
}
static int othr_fit_ready(const othr_fit *f) {
    return f->samples >= OTHR_READY && f->err <= 0.01 * f->base;
}
/* One sample: y against x (the unused dimensions zero), hold = what holding the setpoint would have missed by
 * (the baseline of readiness, squared below). */
static void othr_fit_learn(othr_fit *f, unsigned n, const double x[OTHR_DIM], double y, double hold) {
    if (!isfinite(y) || !isfinite(hold)) {
        return;
    }
    for (unsigned i = 0; i < n; i++) {
        if (!isfinite(x[i])) {
            return;
        }
    }
    const double e = y - othr_fit_eval(f, x);
    f->err += OTHR_FAST * (e * e - f->err);
    f->base += OTHR_FAST * (hold * hold - f->base);
    double Px[OTHR_DIM], k[OTHR_DIM], trace = 0, den;
    for (unsigned i = 0; i < n; i++) {
        trace += f->P[i * OTHR_DIM + i];
    }
    const double lambda = trace > OTHR_P_TRACE ? 1.0 : OTHR_LAMBDA;
    den = lambda;
    for (unsigned i = 0; i < n; i++) {
        double s = 0;
        for (unsigned j = 0; j < n; j++) {
            s += f->P[i * OTHR_DIM + j] * x[j];
        }
        Px[i] = s;
        den += x[i] * s;
    }
    if (!isfinite(den) || den <= 1e-12) {
        return;
    }
    for (unsigned i = 0; i < n; i++) {
        k[i] = Px[i] / den;
    }
    for (unsigned i = 0; i < n; i++) {
        for (unsigned j = i; j < n; j++) {
            double v = (f->P[i * OTHR_DIM + j] - k[i] * Px[j]) / lambda;
            f->P[i * OTHR_DIM + j] = f->P[j * OTHR_DIM + i] = v;
        }
    }
    for (unsigned i = 0; i < n; i++) {
        f->w[i] += k[i] * e;
    }
    ++f->samples;
}
static void othr_key_x(double m, double s, double x[OTHR_DIM]) {
    x[0] = 1.0;
    x[1] = fabs(m);
    x[2] = fabs(s);
    x[3] = fabs(m) * fabs(s);
}
static void othr_wheel_x(double s, double x[OTHR_DIM]) {
    x[0] = 1.0;
    x[1] = fabs(s);
    x[2] = s * s;
    x[3] = 0.0;
}
static void othr_axis_x(double v, double x[OTHR_DIM]) {
    x[0] = v;
    x[1] = 1.0;
    x[2] = x[3] = 0.0;
}
