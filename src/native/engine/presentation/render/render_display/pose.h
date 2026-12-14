/* Render display, part: pose arithmetic in double (no X4 memory): transforms, their product
 * and inverse, a step's motion and its advance, the error statistics. */

/* ---- Pose arithmetic (double; rows convention as players/input/pilot_predict.h) ---- */

static int rdisp_finite(const float f[16]) {
    for (unsigned i = 0; i < 16; i++) {
        if ((i & 3) != 3 && !isfinite(f[i])) {
            return 0;
        }
    }
    return 1;
}
static void rdisp_xf_from(const float f[16], rdisp_xf *x) {
    for (unsigned i = 0; i < 3; i++) {
        x->t[i] = f[i];
        for (unsigned j = 0; j < 3; j++) {
            x->r[3 * i + j] = f[4 * (i + 1) + j];
        }
    }
}
static void rdisp_xf_to(const rdisp_xf *x, float f[16]) { /* the w lanes stay */
    for (unsigned i = 0; i < 3; i++) {
        f[i] = (float)x->t[i];
        for (unsigned j = 0; j < 3; j++) {
            f[4 * (i + 1) + j] = (float)x->r[3 * i + j];
        }
    }
}
static void rdisp_identity(rdisp_xf *x) {
    memset(x, 0, sizeof(*x));
    x->r[0] = x->r[4] = x->r[8] = 1.0;
}
/* a, then b (a in b's frame): p_b = (p R_a + t_a) R_b + t_b. */
static void rdisp_compose(const rdisp_xf *a, const rdisp_xf *b, rdisp_xf *out) {
    rdisp_xf c;
    predict_mul(a->r, b->r, c.r);
    for (unsigned j = 0; j < 3; j++) {
        c.t[j] = a->t[0] * b->r[j] + a->t[1] * b->r[3 + j] + a->t[2] * b->r[6 + j] + b->t[j];
    }
    *out = c;
}
static int rdisp_inverse(const rdisp_xf *a, rdisp_xf *out) {
    const double *m = a->r;
    double c[9] = {m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                   m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                   m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
    double det = m[0] * c[0] + m[1] * c[3] + m[2] * c[6];
    if (!(fabs(det) > 1e-12)) {
        return 0;
    }
    rdisp_xf v;
    for (unsigned i = 0; i < 9; i++) {
        v.r[i] = c[i] / det;
    }
    for (unsigned j = 0; j < 3; j++) {
        v.t[j] = -(a->t[0] * v.r[j] + a->t[1] * v.r[3 + j] + a->t[2] * v.r[6 + j]);
    }
    *out = v;
    return 1;
}
/* The motion from a (step N-1) to b (step N): the translation and the local rotation vector (R_b = Exp(w)
 * R_a). */
static void rdisp_motion_of(const rdisp_xf *a, const rdisp_xf *b, double dp[3], double w[3]) {
    double e[9];
    for (unsigned i = 0; i < 3; i++) {
        dp[i] = b->t[i] - a->t[i];
    }
    predict_mul_transposed(b->r, a->r, e);
    predict_log(e, w);
}
/* b advanced by s steps along that motion (s = -1: a, 0: b, 1: one more step). */
static void rdisp_advance(const rdisp_xf *b, const double dp[3], const double w[3], double s, rdisp_xf *out) {
    double ws[3] = {s * w[0], s * w[1], s * w[2]}, e[9];
    rdisp_xf c;
    predict_exp(ws, e);
    predict_mul(e, b->r, c.r);
    for (unsigned i = 0; i < 3; i++) {
        c.t[i] = b->t[i] + s * dp[i];
    }
    *out = c;
}
static double rdisp_norm3(const double v[3]) {
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}
static int rdisp_is_identity(const rdisp_xf *x) {
    static const double id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (unsigned i = 0; i < 9; i++) {
        if (fabs(x->r[i] - id[i]) > 1e-9) {
            return 0;
        }
    }
    return rdisp_norm3(x->t) <= 1e-6;
}
static void rdisp_stat_add(rdisp_stat *s, double v, const double *edges) {
    if (!(v >= 0)) {
        v = 1e30;
    }
    ++s->n;
    s->sum += v;
    if (v > s->max) {
        s->max = v;
    }
    if (edges) {
        unsigned b = 0;
        while (b < RDISP_BUCKETS - 1 && v >= edges[b]) {
            ++b;
        }
        ++s->bucket[b];
    }
}
/* Prediction error of the constant-motion step: what extrapolating (prev motion, s = 1) gives against
 * the pose the simulation then had. */
static void rdisp_error(const rdisp_xf *prev, const double dp[3], const double w[3], const rdisp_xf *now,
                        rdisp_stat *m, rdisp_stat *rad) {
    rdisp_xf guess;
    rdisp_advance(prev, dp, w, 1.0, &guess);
    double d[3] = {now->t[0] - guess.t[0], now->t[1] - guess.t[1], now->t[2] - guess.t[2]};
    rdisp_stat_add(m, rdisp_norm3(d), rdisp_pos_edges);
    rdisp_stat_add(rad, predict_angle(now->r, guess.r), NULL);
}
