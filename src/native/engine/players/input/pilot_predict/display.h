/* Pilot predict, part: display smoothing: the correction that decays with tau. */

static void predict_offset_apply(const predict_pose *pose, const predict_offset *c, predict_pose *out) {
    double e[9];
    *out = *pose;
    for (unsigned i = 0; i < 3; i++) {
        out->p[i] += c->p[i];
    }
    predict_exp(c->r, e);
    predict_mul(e, out->r, out->r);
}
/* New prediction 'next' versus the continuation of the previous display path:
 * correction = lambda * (correction + jump); a jump beyond the snap bounds
 * (teleport, zone change, mispredicted impulse) clears it instead. */
static int predict_smooth(predict_offset *c, const predict_pose *continuation, const predict_pose *next,
                          double lambda) {
    double e[9], w[3], d[3];
    for (unsigned i = 0; i < 3; i++) {
        d[i] = continuation->p[i] - next->p[i];
    }
    predict_mul_transposed(continuation->r, next->r, e);
    predict_log(e, w);
    for (unsigned i = 0; i < 3; i++) {
        c->p[i] = lambda * (c->p[i] + d[i]);
        c->r[i] = lambda * (c->r[i] + w[i]);
    }
    if (sqrt(predict_dot3(c->p, c->p)) > PREDICT_SNAP_POSITION ||
        sqrt(predict_dot3(c->r, c->r)) > PREDICT_SNAP_ANGLE) {
        memset(c, 0, sizeof(*c));
        return 1;
    }
    return 0;
}
static void predict_stat_add(predict_stat *s, double value, const double edges[PREDICT_BUCKETS - 1]) {
    unsigned b = 0;
    while (b < PREDICT_BUCKETS - 1 && value >= edges[b]) {
        ++b;
    }
    ++s->n;
    s->sum += value;
    s->sq += value * value;
    if (value > s->max) {
        s->max = value;
    }
    ++s->bucket[b];
}
