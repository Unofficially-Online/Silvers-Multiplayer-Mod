/* Pilot eye, part: X4's composition of poses, the identity, rigid seats, the seat delta D. */

/* ---- Pose arithmetic ---- */

/* X4's composition of PosRots (16 floats: translation, then three rows; row vectors): the child's pose
 * in the parent's frame, all four lanes as X4's SSE code computes them. */
static void peye_compose(const float child[16], const float parent[16], float out[16]) {
    float r[16];
    for (unsigned j = 0; j < 4; j++) {
        float x = child[j < 3 ? 0 : 3], y = child[j < 3 ? 1 : 3], z = child[j < 3 ? 2 : 3];
        r[j] = x * parent[4 + j] + y * parent[8 + j] + z * parent[12 + j] + parent[j];
    }
    for (unsigned i = 1; i < 4; i++) {
        for (unsigned j = 0; j < 4; j++) {
            r[4 * i + j] = child[4 * i] * parent[4 + j] + child[4 * i + 1] * parent[8 + j] +
                           child[4 * i + 2] * parent[12 + j];
        }
    }
    memcpy(out, r, sizeof(r));
}
static void peye_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[4] = m[9] = m[14] = 1.0f;
}
/* A pose with D applied; the w lanes stay the pose's own. */
static void peye_apply(const float pose[16], float out[16]) {
    float r[16];
    if (peye_seat_mode) {
        memcpy(r, peye_seat_pose, sizeof(r));
    } else {
        peye_compose(pose, peye_delta, r);
    }
    for (unsigned i = 0; i < 4; i++) {
        r[4 * i + 3] = pose[4 * i + 3];
    }
    memcpy(out, r, sizeof(r));
}
/* A seat as X4 returns it: finite, orthonormal rows. */
static int peye_rigid(const float s[16]) {
    for (unsigned i = 0; i < 16; i++) {
        if (!isfinite(s[i])) {
            return 0;
        }
    }
    for (unsigned a = 1; a < 4; a++) {
        for (unsigned b = 1; b < 4; b++) {
            double dot = 0;
            for (unsigned k = 0; k < 3; k++) {
                dot += (double)s[4 * a + k] * (double)s[4 * b + k];
            }
            if (fabs(dot - (a == b ? 1.0 : 0.0)) > PEYE_RIGID) {
                return 0;
            }
        }
    }
    return 1;
}
/* D = slot k's seat after the inverse of slot 1's (row vectors: v*R1^T*Rk + (Tk - T1*R1^T*Rk)); 1 when it moves
 * the eye, 0 when it is the same seat (D then identity). */
static int peye_delta_from(const float s1[16], const float sk[16], float d[16]) {
    double r1[3][3], rk[3][3], t1[3], tk[3], dr[3][3], it[3], dt[3];
    int moves = 0;
    for (unsigned i = 0; i < 3; i++) {
        t1[i] = s1[i];
        tk[i] = sk[i];
        for (unsigned k = 0; k < 3; k++) {
            r1[i][k] = s1[4 * (i + 1) + k];
            rk[i][k] = sk[4 * (i + 1) + k];
        }
    }
    for (unsigned j = 0; j < 3; j++) {
        it[j] = -(t1[0] * r1[j][0] + t1[1] * r1[j][1] + t1[2] * r1[j][2]); /* -T1*R1^T */
    }
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            dr[i][j] = r1[0][i] * rk[0][j] + r1[1][i] * rk[1][j] + r1[2][i] * rk[2][j];
        }
    }
    for (unsigned j = 0; j < 3; j++) {
        dt[j] = it[0] * rk[0][j] + it[1] * rk[1][j] + it[2] * rk[2][j] + tk[j];
    }
    memset(d, 0, 16 * sizeof(float));
    for (unsigned j = 0; j < 3; j++) {
        d[j] = (float)dt[j];
        if (fabs(dt[j]) > PEYE_SAME_TRANSLATION) {
            moves = 1;
        }
        for (unsigned i = 0; i < 3; i++) {
            d[4 * (i + 1) + j] = (float)dr[i][j];
            if (fabs(dr[i][j] - (i == j ? 1.0 : 0.0)) > PEYE_SAME_ROTATION) {
                moves = 1;
            }
        }
    }
    if (!moves) {
        peye_identity(d);
    }
    return moves;
}
