/* Render radar, part: frames and angles (the heading's frame, a turn about the vertical,
 * products, angles and differences of rotations). */

/* ---- Frames and angles ---- */

/* The controller's frame of a pose's heading, Y(psi); 0 when the z row is (nearly) vertical. */
static int rradar_heading(const rdisp_xf *x, double y[9]) {
    double fx = x->r[6], fz = x->r[8], n = sqrt(fx * fx + fz * fz);
    if (!(n > 1e-3)) {
        return 0;
    }
    fx /= n;
    fz /= n;
    y[0] = fz;
    y[1] = 0;
    y[2] = -fx;
    y[3] = 0;
    y[4] = 1;
    y[5] = 0;
    y[6] = fx;
    y[7] = 0;
    y[8] = fz;
    return 1;
}
/* A frame that is a turn about the vertical (rradar_heading's Y(psi)) within RRADAR_MODEL_TOL; out: that Y
 * made exact from its heading. */
static int rradar_yaw_frame(const double f[9], double out[9]) {
    const double t = RRADAR_MODEL_TOL;
    if (!(fabs(f[1]) <= t && fabs(f[3]) <= t && fabs(f[5]) <= t && fabs(f[7]) <= t && fabs(f[4] - 1.0) <= t &&
          fabs(f[0] - f[8]) <= t && fabs(f[2] + f[6]) <= t)) {
        return 0;
    }
    double fz = (f[0] + f[8]) / 2, fx = (f[6] - f[2]) / 2, n = sqrt(fx * fx + fz * fz);
    if (!(fabs(n - 1.0) <= t)) {
        return 0;
    }
    fx /= n;
    fz /= n;
    out[0] = fz;
    out[1] = 0;
    out[2] = -fx;
    out[3] = 0;
    out[4] = 1;
    out[5] = 0;
    out[6] = fx;
    out[7] = 0;
    out[8] = fz;
    return 1;
}
static void rradar_tmul(const double a[9], const double b[9], double out[9]) { /* a^T b */
    double t[9];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            t[3 * i + j] = a[i] * b[j] + a[3 + i] * b[3 + j] + a[6 + i] * b[6 + j];
        }
    }
    memcpy(out, t, sizeof(t));
}
/* The angle between two frames, right up to pi: predict_angle's log vector is 0 for a half turn (its sine
 * part vanishes), and a half turn is exactly what the turn bound must see (two headings either side of the
 * vertical). */
static double rradar_angle(const double a[9], const double b[9]) {
    double e[9];
    rradar_tmul(a, b, e);
    const double s0 = (e[5] - e[7]) * 0.5, s1 = (e[6] - e[2]) * 0.5, s2 = (e[1] - e[3]) * 0.5;
    return atan2(sqrt(s0 * s0 + s1 * s1 + s2 * s2), (e[0] + e[4] + e[8] - 1.0) * 0.5);
}
static double rradar_diff(const double a[9], const double b[9]) {
    double m = 0;
    for (unsigned i = 0; i < 9; i++) {
        double d = fabs(a[i] - b[i]);
        if (!(d <= m)) {
            m = d;
        }
    }
    return m;
}
