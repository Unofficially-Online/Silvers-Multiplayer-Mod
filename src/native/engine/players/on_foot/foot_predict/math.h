/* Foot predict, part: vectors and poses. */

/* ---- Vectors and poses ---- */

static double fpred_dot(const double *a, const double *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static void fpred_cross(const double *a, const double *b, double *out) {
    const double t[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    memcpy(out, t, sizeof(t));
}
static int fpred_unit(double *v) {
    const double n = sqrt(fpred_dot(v, v));
    if (!(n > 1e-9)) {
        return 0;
    }
    for (unsigned i = 0; i < 3; i++) {
        v[i] /= n;
    }
    return 1;
}
static double fpred_distance(const double *a, const double *b) {
    const double d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return sqrt(fpred_dot(d, d));
}
/* v turned about the unit axis by angle (right hand). */
static void fpred_turn(const double *v, const double *axis, double angle, double *out) {
    double k[3];
    const double c = cos(angle), s = sin(angle), d = fpred_dot(axis, v);
    fpred_cross(axis, v, k);
    double t[3];
    for (unsigned i = 0; i < 3; i++) {
        t[i] = v[i] * c + k[i] * s + axis[i] * d * (1.0 - c);
    }
    memcpy(out, t, sizeof(t));
}
static void fpred_turn_rows(rdisp_xf *x, const double *axis, double angle) {
    for (unsigned i = 0; i < 3; i++) {
        fpred_turn(x->r + 3 * i, axis, angle, x->r + 3 * i);
    }
}
/* The room's up (y) square to the camera's right axis (row 0): the axis the walk turns about. */
static void fpred_up(const rdisp_xf *x, double *u) {
    double right[3] = {x->r[0], x->r[1], x->r[2]};
    u[0] = 0;
    u[1] = 1;
    u[2] = 0;
    if (!fpred_unit(right)) {
        return;
    }
    for (unsigned i = 0; i < 3; i++) {
        u[i] -= right[1] * right[i];
    }
    if (!fpred_unit(u)) {
        u[0] = 0;
        u[1] = 1;
        u[2] = 0;
    }
}
static double fpred_pitch(const rdisp_xf *x, const double *u) {
    double d = fpred_dot(x->r + 6, u);
    d = d > 1 ? 1 : d < -1 ? -1 : d;
    return asin(d);
}
/* The yaw of b against a about u (the right axes in the floor's plane). */
static double fpred_yaw(const rdisp_xf *a, const rdisp_xf *b, const double *u) {
    double ra[3], rb[3], c[3];
    for (unsigned i = 0; i < 3; i++) {
        ra[i] = a->r[i] - fpred_dot(a->r, u) * u[i];
        rb[i] = b->r[i] - fpred_dot(b->r, u) * u[i];
    }
    fpred_cross(ra, rb, c);
    return atan2(fpred_dot(u, c), fpred_dot(ra, rb));
}
/* The pitch changed by d about the camera's right axis: the forward row's elevation over the floor grows by
 * d. */
static void fpred_pitch_by(rdisp_xf *x, const double *u, double d) {
    double axis[3] = {x->r[0], x->r[1], x->r[2]}, c[3];
    if (d == 0 || !fpred_unit(axis)) {
        return;
    }
    fpred_cross(axis, x->r + 6, c);
    fpred_turn_rows(x, axis, fpred_dot(c, u) >= 0 ? d : -d);
}
/* The heading in the floor's plane: forward h and right rt. */
static int fpred_axes(const rdisp_xf *x, const double *u, double *h, double *rt) {
    for (unsigned i = 0; i < 3; i++) {
        h[i] = x->r[6 + i] - fpred_dot(x->r + 6, u) * u[i];
        rt[i] = x->r[i] - fpred_dot(x->r, u) * u[i];
    }
    return fpred_unit(h) && fpred_unit(rt);
}
/* a advanced by f along its motion to b (f = 1: b; past 1 on along it). */
static void fpred_between(const rdisp_xf *a, const rdisp_xf *b, double f, rdisp_xf *out) {
    double dp[3], w[3];
    rdisp_motion_of(a, b, dp, w);
    rdisp_advance(a, dp, w, f, out);
}
