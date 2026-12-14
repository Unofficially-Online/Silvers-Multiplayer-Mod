/* Pilot predict, part: rotations and poses.
 * Row convention: a parent vector = the sum of local components times the rows.
 * Also used by own_predict, the render modules, own_solver, near_solver and foot_predict. */

static double predict_dot3(const double *a, const double *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static void predict_mul(const double a[9], const double b[9], double out[9]) {
    double t[9];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            t[3 * i + j] = a[3 * i] * b[j] + a[3 * i + 1] * b[3 + j] + a[3 * i + 2] * b[6 + j];
        }
    }
    memcpy(out, t, sizeof(t));
}
static void predict_mul_transposed(const double a[9], const double b[9], double out[9]) { /* a * b^T */
    double t[9];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            t[3 * i + j] = predict_dot3(a + 3 * i, b + 3 * j);
        }
    }
    memcpy(out, t, sizeof(t));
}
/* Rotation vector of E (the rotation that takes R0 to R1 = E * R0, in R0's local frame). */
static void predict_log(const double e[9], double w[3]) {
    double s[3] = {(e[5] - e[7]) * 0.5, (e[6] - e[2]) * 0.5, (e[1] - e[3]) * 0.5},
           c = (e[0] + e[4] + e[8] - 1.0) * 0.5;
    double n = sqrt(predict_dot3(s, s));
    if (c > 1.0) {
        c = 1.0;
    }
    if (c < -1.0) {
        c = -1.0;
    }
    double theta = atan2(n, c), k = n > 1e-12 ? theta / n : 1.0;
    for (unsigned i = 0; i < 3; i++) {
        w[i] = s[i] * k;
    }
}
static void predict_exp(const double w[3], double e[9]) {
    double theta = sqrt(predict_dot3(w, w));
    if (theta < 1e-12) {
        static const double identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        memcpy(e, identity, sizeof(identity));
        e[1] = w[2];
        e[2] = -w[1];
        e[3] = -w[2];
        e[5] = w[0];
        e[6] = w[1];
        e[7] = -w[0];
        return;
    }
    double k[3] = {w[0] / theta, w[1] / theta, w[2] / theta}, c = cos(theta), s = sin(theta), v = 1.0 - c;
    /* Row i: the local basis vector e_i rotated by theta about k (Rodrigues). */
    e[0] = c + k[0] * k[0] * v;
    e[1] = k[2] * s + k[0] * k[1] * v;
    e[2] = -k[1] * s + k[0] * k[2] * v;
    e[3] = -k[2] * s + k[1] * k[0] * v;
    e[4] = c + k[1] * k[1] * v;
    e[5] = k[0] * s + k[1] * k[2] * v;
    e[6] = k[1] * s + k[2] * k[0] * v;
    e[7] = -k[0] * s + k[2] * k[1] * v;
    e[8] = c + k[2] * k[2] * v;
}
static void predict_cross(const double *a, const double *b, double *out) {
    double t[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    memcpy(out, t, sizeof(t));
}
/* Gram-Schmidt from z (forward) and y (up); x keeps the basis' handedness. */
static void predict_orthonormalize(double r[9]) {
    double *x = r, *y = r + 3, *z = r + 6, c[3];
    predict_cross(y, z, c);
    double handed = predict_dot3(x, c) < 0 ? -1.0 : 1.0, n = sqrt(predict_dot3(z, z));
    for (unsigned i = 0; i < 3; i++) {
        z[i] /= n;
    }
    double d = predict_dot3(y, z);
    for (unsigned i = 0; i < 3; i++) {
        y[i] -= d * z[i];
    }
    n = sqrt(predict_dot3(y, y));
    for (unsigned i = 0; i < 3; i++) {
        y[i] /= n;
    }
    predict_cross(y, z, c);
    for (unsigned i = 0; i < 3; i++) {
        x[i] = handed * c[i];
    }
}
static double predict_angle(const double a[9], const double b[9]) {
    double e[9], w[3];
    predict_mul_transposed(a, b, e);
    predict_log(e, w);
    return sqrt(predict_dot3(w, w));
}
static double predict_distance(const predict_pose *a, const predict_pose *b) {
    double d[3] = {a->p[0] - b->p[0], a->p[1] - b->p[1], a->p[2] - b->p[2]};
    return sqrt(predict_dot3(d, d));
}
/* A bank's first four float vectors: position, then the three axes. */
static int predict_pose_from_bank(const float bank[16], predict_pose *out) {
    for (unsigned i = 0; i < 16; i++) {
        if ((i & 3) != 3 && !isfinite(bank[i])) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        out->p[i] = bank[i];
        for (unsigned j = 0; j < 3; j++) {
            out->r[3 * i + j] = bank[4 * (i + 1) + j];
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        double n = predict_dot3(out->r + 3 * i, out->r + 3 * i);
        if (fabs(n - 1.0) > 2e-3) {
            return 0;
        }
        for (unsigned j = i + 1; j < 3; j++) {
            if (fabs(predict_dot3(out->r + 3 * i, out->r + 3 * j)) > 2e-3) {
                return 0;
            }
        }
    }
    return 1;
}
static void predict_rates(const predict_pose *from, const predict_pose *to, double dt,
                          double v[PREDICT_AXES]) {
    double d[3] = {to->p[0] - from->p[0], to->p[1] - from->p[1], to->p[2] - from->p[2]}, e[9];
    for (unsigned i = 0; i < 3; i++) {
        v[i] = predict_dot3(d, from->r + 3 * i) / dt;
    }
    predict_mul_transposed(to->r, from->r, e);
    predict_log(e, v + 3);
    for (unsigned i = 3; i < 6; i++) {
        v[i] /= dt;
    }
}
static void predict_advance(predict_pose *pose, const double v[PREDICT_AXES], double dt) {
    double w[3] = {v[3] * dt, v[4] * dt, v[5] * dt}, e[9];
    for (unsigned i = 0; i < 3; i++) {
        pose->p[i] += (v[0] * pose->r[i] + v[1] * pose->r[3 + i] + v[2] * pose->r[6 + i]) * dt;
    }
    predict_exp(w, e);
    predict_mul(e, pose->r, pose->r);
    predict_orthonormalize(pose->r);
}
