/* Pilot aim present, part: the joints that point the muzzle at the aim: damped Gauss-Newton on X4's own
 * forward kinematics. */

/* The muzzle frame with the trial values (the value slot answers them while paimp_active). */
static int paimp_fk(paimp_gun *g, const float *v, float m[16]) {
    for (unsigned k = 0; k < g->count; k++) {
        g->j[k].value = v[k];
    }
    memset(m, 0, 64);
    if (!paimp_fn.muzzle || !paimp_fn.muzzle(g->gun, m)) {
        return 0;
    }
    for (unsigned i = 0; i < 16; i++) {
        if (!isfinite(m[i])) {
            return 0;
        }
    }
    return 1;
}
/* The barrel's error against the aim (gun frame): the muzzle's x and y rows on the unit direction to the aim;
 * 0 off behind. */
static int paimp_residual(const float m[16], const float aim[3], float r[2]) {
    float d[3] = {aim[0] - m[0], aim[1] - m[1], aim[2] - m[2]};
    const float n2 = paim_dot(d, d);
    if (!(n2 > 1e-6f)) {
        return 0;
    }
    const float inv = 1.0f / sqrtf(n2);
    for (unsigned i = 0; i < 3; i++) {
        d[i] *= inv;
    }
    r[0] = paim_dot(m + 4, d);
    r[1] = paim_dot(m + 8, d);
    return paim_dot(m + 12, d) > 0.0f;
}
/* Small symmetric positive system (n <= PAIMP_JOINTS), Gaussian elimination: 1 solved. */
static int paimp_solve(float a[PAIMP_JOINTS][PAIMP_JOINTS], float b[PAIMP_JOINTS], unsigned n) {
    for (unsigned c = 0; c < n; c++) {
        unsigned p = c;
        for (unsigned r = c + 1; r < n; r++) {
            if (fabsf(a[r][c]) > fabsf(a[p][c])) {
                p = r;
            }
        }
        if (!(fabsf(a[p][c]) > 1e-12f)) {
            return 0;
        }
        if (p != c) {
            for (unsigned k = 0; k < n; k++) {
                float x = a[c][k];
                a[c][k] = a[p][k];
                a[p][k] = x;
            }
            float x = b[c];
            b[c] = b[p];
            b[p] = x;
        }
        for (unsigned r = c + 1; r < n; r++) {
            const float f = a[r][c] / a[c][c];
            for (unsigned k = c; k < n; k++) {
                a[r][k] -= f * a[c][k];
            }
            b[r] -= f * b[c];
        }
    }
    for (unsigned c = n; c-- > 0;) {
        float x = b[c];
        for (unsigned k = c + 1; k < n; k++) {
            x -= a[c][k] * b[k];
        }
        b[c] = x / a[c][c];
    }
    return 1;
}
/* The joints that point the muzzle at the aim (gun frame), inside their limits: damped Gauss-Newton on X4's
 * own forward kinematics. 1 with the values in g (converged, or held at a limit), 0 not solved (the values
 * back at the simulation's). */
static int paimp_ik(paimp_gun *g, const float aim[3]) {
    float v[PAIMP_JOINTS], m[16], r[2], best = -1.0f;
    unsigned n = g->count;
    int clamped = 0;
    for (unsigned k = 0; k < n; k++) {
        v[k] = g->j[k].sim;
    }
    for (unsigned it = 0; it < PAIMP_ITERATIONS; it++) {
        if (!paimp_fk(g, v, m) || !paimp_residual(m, aim, r)) {
            break;
        }
        best = sqrtf(r[0] * r[0] + r[1] * r[1]);
        if (best < PAIMP_CONVERGED) {
            break;
        }
        float jac[2][PAIMP_JOINTS], a[PAIMP_JOINTS][PAIMP_JOINTS], b[PAIMP_JOINTS];
        for (unsigned k = 0; k < n; k++) {
            float w[PAIMP_JOINTS], mk[16], rk[2] = {r[0], r[1]};
            memcpy(w, v, sizeof(w));
            if (paimp_rotation(&g->j[k])) {
                w[k] += PAIMP_STEP;
                if (!paimp_fk(g, w, mk) || !paimp_residual(mk, aim, rk)) {
                    rk[0] = r[0];
                    rk[1] = r[1];
                }
            }
            jac[0][k] = (rk[0] - r[0]) / PAIMP_STEP;
            jac[1][k] = (rk[1] - r[1]) / PAIMP_STEP;
        }
        for (unsigned p = 0; p < n; p++) {
            b[p] = -(jac[0][p] * r[0] + jac[1][p] * r[1]);
            for (unsigned q = 0; q < n; q++) {
                a[p][q] = jac[0][p] * jac[0][q] + jac[1][p] * jac[1][q] + (p == q ? PAIMP_DAMPING : 0.0f);
            }
        }
        if (!paimp_solve(a, b, n)) {
            break;
        }
        clamped = 0;
        for (unsigned k = 0; k < n; k++) {
            if (!paimp_rotation(&g->j[k])) {
                continue;
            }
            float x = v[k] + b[k];
            if (x < g->j[k].lo) {
                x = g->j[k].lo;
                clamped = 1;
            }
            if (x > g->j[k].hi) {
                x = g->j[k].hi;
                clamped = 1;
            }
            v[k] = x;
        }
    }
    if (paimp_fk(g, v, m) && paimp_residual(m, aim, r)) {
        best = sqrtf(r[0] * r[0] + r[1] * r[1]);
    } else {
        best = -1.0f;
    }
    paimp_last_error = best;
    if (!(best >= 0.0f) || (!clamped && best > PAIMP_CONVERGED * 10.0f)) {
        for (unsigned k = 0; k < n; k++) {
            g->j[k].value = g->j[k].sim;
        }
        return 0;
    }
    if (clamped) {
        ++paimp_clamped;
    }
    for (unsigned k = 0; k < n; k++) {
        g->j[k].value = v[k];
    }
    return 1;
}
/* The aim (space) into the gun's frame: the transpose of its axes (orthonormal) on the offset. */
static int paimp_to_gun(unsigned char *gun, void *space, const float in[3], float out[3]) {
    float t[16];
    pstk_identity(t);
    pstk_fn.transform(gun, t, space, 0);
    const float d[3] = {in[0] - t[0], in[1] - t[1], in[2] - t[2]};
    out[0] = paim_dot(d, t + 4);
    out[1] = paim_dot(d, t + 8);
    out[2] = paim_dot(d, t + 12);
    return isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2]);
}
