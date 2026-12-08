/* Own predict, part: the held controls folded from stock records, recursive least squares and the
 * command model. */

/* ---- Features: the held controls of a slot, folded from its stock records ---- */

static int opred_index(const uint16_t *list, unsigned count, unsigned id) {
    for (unsigned i = 0; i < count; i++) {
        if (list[i] == id) {
            return (int)i;
        }
    }
    return -1;
}
/* One record's events in order: ranges and states are held, the wheel (range 0xa) is an impulse of
 * its own tick, actions and SPACE edges are counted (not modelled). A record without the cursor
 * flag has zero cursor outputs (d95180 then reads zero). */
static void opred_fold(opred_held *h, const pstk_record *r, uint64_t *actions, uint64_t *edges) {
    int wheel = opred_index(pstk_replay_ranges, OPRED_RANGES, 0xa);
    if (wheel >= 0) {
        h->range[wheel] = 0.0f;
    }
    for (unsigned i = 0; i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        int at;
        if (e->kind == PSTK_RANGE && (at = opred_index(pstk_replay_ranges, OPRED_RANGES, e->id)) >= 0) {
            float f;
            memcpy(&f, &e->value, 4);
            if (isfinite(f)) {
                h->range[at] = f;
            }
        } else if (e->kind == PSTK_STATE &&
                   (at = opred_index(pstk_replay_states, OPRED_STATES, e->id)) >= 0) {
            h->state[at] = e->value ? 1 : 0;
        } else if (e->kind == PSTK_ACTION) {
            if (actions) {
                ++*actions;
            }
        } else if (e->kind == PSTK_SPACE) {
            if (edges) {
                ++*edges;
            }
        }
    }
    for (unsigned i = 0; i < OPRED_CURSOR; i++) {
        h->cursor[i] = (r->flags & PSTK_FLAG_CURSOR) && isfinite(r->cursor[i]) ? r->cursor[i] : 0.0f;
    }
}
static void opred_features(const opred_held *h, double phi[OPRED_FEATURES]) {
    for (unsigned i = 0; i < OPRED_CURSOR; i++) {
        phi[i] = h->cursor[i];
    }
    for (unsigned i = 0; i < OPRED_RANGES; i++) {
        phi[OPRED_CURSOR + i] = h->range[i];
    }
    for (unsigned i = 0; i < OPRED_STATES; i++) {
        phi[OPRED_CURSOR + OPRED_RANGES + i] = h->state[i];
    }
}
/* The record a slot applies at tick t, from the staging ring (consumed entries keep their bytes). */
static int opred_record_applied(unsigned slot, uint64_t t, pstk_record *r) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const pstk_staged *e = &pstk_ring[slot - 1][t % PSTK_RING];
    return e->tick == t && e->length && pstk_decode(e->bytes, e->length, r);
}
/* A record that applies at t > now: the own slot's from this client's capture ring, another slot's
 * once it has arrived (staged and not yet consumed). */
static int opred_record_pending(unsigned slot, int own, uint64_t t, pstk_record *r) {
    if (own) {
        if (pilot_delay_of) { /* the delay follows the step rate: the capture whose record applies at t, if any */
            for (uint64_t c = t > 1 ? t - 1 : 0; c && t - c <= OPRED_HORIZON_MAX + 2u; c--) {
                const pstk_local *l = &pstk_locals[c % PSTK_RING];
                if (l->used && l->capture == c && l->apply == t) {
                    return pstk_decode(l->bytes, l->length, r);
                }
            }
            return 0;
        }
        if (t < pilot_delay) {
            return 0;
        }
        const pstk_local *l = &pstk_locals[(t - pilot_delay) % PSTK_RING];
        return l->used && l->capture == t - pilot_delay && l->apply == t &&
               pstk_decode(l->bytes, l->length, r);
    }
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const pstk_staged *e = &pstk_ring[slot - 1][t % PSTK_RING];
    return e->present && e->tick == t && pstk_decode(e->bytes, e->length, r);
}

/* ---- Recursive least squares (P symmetric, row major) ---- */

static void opred_rls_init(double *P, unsigned n) {
    memset(P, 0, (size_t)n * n * sizeof(double));
    for (unsigned i = 0; i < n; i++) {
        P[i * n + i] = OPRED_P0;
    }
}
/* Gain k = P x / (lambda + x'Px), then P = (P - k x'P) / lambda; no forgetting while the trace is
 * above its bound. 0 for a degenerate or non-finite update (P unchanged). */
static int opred_rls_gain(double *P, unsigned n, const double *x, double *k) {
    double Px[OPRED_CMD_DIM], trace = 0, den;
    for (unsigned i = 0; i < n; i++) {
        trace += P[i * n + i];
    }
    double lambda = trace > OPRED_P_TRACE ? 1.0 : OPRED_LAMBDA;
    den = lambda;
    for (unsigned i = 0; i < n; i++) {
        double s = 0;
        for (unsigned j = 0; j < n; j++) {
            s += P[i * n + j] * x[j];
        }
        Px[i] = s;
        den += x[i] * s;
    }
    if (!isfinite(den) || den <= 1e-12) {
        return 0;
    }
    for (unsigned i = 0; i < n; i++) {
        k[i] = Px[i] / den;
    }
    for (unsigned i = 0; i < n; i++) {
        for (unsigned j = i; j < n; j++) {
            double v = (P[i * n + j] - k[i] * Px[j]) / lambda;
            P[i * n + j] = P[j * n + i] = v;
        }
    }
    return 1;
}
static double opred_dot(const double *a, const double *b, unsigned n) {
    double s = 0;
    for (unsigned i = 0; i < n; i++) {
        s += a[i] * b[i];
    }
    return s;
}

/* ---- The command model ---- */

static void opred_command_reset(opred_command *m) {
    memset(m, 0, sizeof(*m));
    opred_rls_init(m->P, OPRED_CMD_DIM);
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        m->w[c][c] = 1.0; /* the prior: hold */
    }
}
static void opred_command_input(const double u_prev[OPRED_CHANNELS], const double phi[OPRED_FEATURES],
                                double x[OPRED_CMD_DIM]) {
    memcpy(x, u_prev, OPRED_CHANNELS * sizeof(double));
    memcpy(x + OPRED_CHANNELS, phi, OPRED_FEATURES * sizeof(double));
    x[OPRED_CMD_DIM - 1] = 1.0;
}
static int opred_command_ready(const opred_command *m, unsigned c) {
    return m->samples >= OPRED_READY && m->err_model[c] < OPRED_BETTER * m->err_hold[c];
}
/* One authoritative tick: u_prev and phi -> u_now. */
static void opred_command_learn(opred_command *m, const double u_prev[OPRED_CHANNELS],
                                const double phi[OPRED_FEATURES], const double u_now[OPRED_CHANNELS]) {
    double x[OPRED_CMD_DIM], k[OPRED_CMD_DIM], e[OPRED_CHANNELS];
    opred_command_input(u_prev, phi, x);
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (!isfinite(u_now[c]) || !isfinite(u_prev[c])) {
            return;
        }
        e[c] = u_now[c] - opred_dot(m->w[c], x, OPRED_CMD_DIM);
        double hold = u_now[c] - u_prev[c];
        m->err_model[c] += OPRED_SLOW * (e[c] * e[c] - m->err_model[c]);
        m->err_hold[c] += OPRED_SLOW * (hold * hold - m->err_hold[c]);
        if (!m->seen || u_now[c] < m->lo[c]) {
            m->lo[c] = u_now[c];
        }
        if (!m->seen || u_now[c] > m->hi[c]) {
            m->hi[c] = u_now[c];
        }
    }
    m->seen = 1;
    if (!opred_rls_gain(m->P, OPRED_CMD_DIM, x, k)) {
        return;
    }
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        for (unsigned i = 0; i < OPRED_CMD_DIM; i++) {
            m->w[c][i] += k[i] * e[c];
        }
    }
    ++m->samples;
}
/* One predicted step: a ready channel from its model (clamped to the range seen, with a tenth of
 * it as margin), any other held. */
static void opred_command_step(const opred_command *m, const double u_prev[OPRED_CHANNELS],
                               const double phi[OPRED_FEATURES], double u[OPRED_CHANNELS]) {
    double x[OPRED_CMD_DIM];
    opred_command_input(u_prev, phi, x);
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        double v = u_prev[c];
        if (opred_command_ready(m, c)) {
            double margin = 0.1 * (m->hi[c] - m->lo[c]), y = opred_dot(m->w[c], x, OPRED_CMD_DIM);
            if (isfinite(y)) {
                v = y < m->lo[c] - margin ? m->lo[c] - margin : y > m->hi[c] + margin ? m->hi[c] + margin : y;
            }
        }
        u[c] = v;
    }
}
