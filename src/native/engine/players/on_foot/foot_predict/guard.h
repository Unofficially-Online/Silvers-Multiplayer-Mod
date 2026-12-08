/* Foot predict, part: the guard and the walls. */

/* ---- The guard ---- */

/* The walk keys against what the player did this step. Held walk keys that move it at less than FPRED_STUCK
 * of their speed (a wall: fpred_wall_step), or a jump in speed beyond both what the keys of the last half
 * second ask for and the speeds it had then (X4 moving the player itself), hold the model's place back for
 * FPRED_GUARD_TICKS: drawn where the simulation is, eased from where it was. The speeds seen count too, so a
 * faster walk than learned so far does not set it off. */
static void fpred_guard_step(fpred_slot *p, uint64_t n) {
    if (p->guard) {
        --p->guard;
    }
    if (!p->have_v) {
        return;
    }
    double vh[3];
    for (unsigned i = 0; i < 3; i++) {
        vh[i] = p->v[i] - fpred_dot(p->v, p->up) * p->up[i];
    }
    const double speed = sqrt(fpred_dot(vh, vh));
    double seen = 0;
    for (unsigned j = 1; j <= fpred_quiet_ticks() && j < FPRED_SEEN && j < n; j++) {
        const unsigned k = (unsigned)((n - j) % FPRED_SEEN);
        if (p->seen_at[k] == n - j && p->seen[k] > seen) {
            seen = p->seen[k];
        }
    }
    const unsigned at = (unsigned)(n % FPRED_SEEN);
    p->seen_at[at] = n;
    p->seen[at] = speed;
    const fpred_in *in = n > p->lag ? fpred_in_at(p, n - p->lag) : NULL;
    if (!in) {
        return;
    }
    double expect = 0, most = seen;
    int held = 1;
    for (unsigned j = 0; j < fpred_quiet_ticks(); j++) {
        const fpred_in *q = n > p->lag + j ? fpred_in_at(p, n - p->lag - j) : NULL;
        if (!q) {
            held = 0;
            break;
        }
        double e = 0;
        if (q->fwd != 0) {
            e += fabs(q->fwd) * fpred_speed(p, 0, q);
        }
        if (q->strafe != 0) {
            e += fabs(q->strafe) * fpred_speed(p, 1, q);
        }
        if (!j) {
            expect = e;
        }
        if (e > most) {
            most = e;
        }
        if (j < FPRED_STUCK_TICKS && !fpred_same_motion(q, in)) {
            held = 0;
        }
    }
    /* Stuck: along the way the keys ask for, less than FPRED_STUCK of its speed and no gain on it (a reversal
     * through standing still gains on it at the walk's acceleration). */
    int stuck = 0;
    double h[3], rt[3], target[3];
    if (held && expect > 0.5 && p->have_v_prev && fpred_axes(&p->pose, p->up, h, rt)) {
        fpred_desired(p, in, h, rt, target);
        const double want = sqrt(fpred_dot(target, target));
        if (want > 0.5) {
            double along = 0, gain = 0;
            for (unsigned i = 0; i < 3; i++) {
                along += vh[i] * target[i] / want;
                gain += (p->v[i] - p->v_prev[i]) * target[i] / want;
            }
            stuck = along < FPRED_STUCK * want && gain < FPRED_STUCK_ACC * gate_tick_dt();
        }
    }
    const int pushed = speed > FPRED_PUSHED_K * most + FPRED_PUSHED_M;
    if (pushed) {
        p->seen[at] = seen; /* carried on: measured against the speed before it */
    }
    if (stuck) {
        if (!p->stuck) {
            ++fpred_guards[1];
        }
        p->guard_at = n;
    } /* a wall (fpred_wall_step): the way off it stays predicted */
    p->stuck = stuck;
    if (pushed) {
        if (!p->guard) {
            ++fpred_guards[2];
        }
        p->guard = FPRED_GUARD_TICKS;
        p->guard_at = n;
    }
}

/* ---- The walls ---- */

static unsigned fpred_seat_ticks(void) {
    return (unsigned)ceil(FPRED_SEAT_S / gate_tick_dt());
}
/* This step's velocity against what the keys of its update ask of the one before (X4's rule): less, with no
 * way on along the missing part, is a wall. */
static void fpred_wall_step(fpred_slot *p, uint64_t n) {
    const fpred_in *in = n > p->lag ? fpred_in_at(p, n - p->lag) : NULL;
    double h[3], rt[3], target[3], want[3], e[3], vh[3];
    /* walls the walker has passed */
    for (unsigned i = 0; i < FPRED_WALLS; i++) {
        if (p->walls[i].room && (double)(n - p->walls[i].at) * gate_tick_dt() > 120.0) {
            p->walls[i].room = NULL; /* two minutes: forgotten */
        }
        if (p->walls[i].room != p->room || !p->room) {
            continue;
        }
        double d[3], side = 0, s = 0;
        for (unsigned k = 0; k < 3; k++) {
            d[k] = p->pose.t[k] - p->walls[i].p[k];
            s += d[k] * p->walls[i].n[k];
        }
        for (unsigned k = 0; k < 3; k++) {
            const double q = d[k] - s * p->walls[i].n[k];
            side += q * q;
        }
        if (s > 0.2 && side < FPRED_WALL_REACH * FPRED_WALL_REACH) {
            p->walls[i].room = NULL;
        }
    }
    if (!in || !p->have_v || !p->have_v_prev || p->guard || !fpred_axes(&p->pose, p->up, h, rt)) {
        p->have_want = 0;
        return;
    }
    fpred_desired(p, in, h, rt, target);
    for (unsigned i = 0; i < 3; i++) {
        vh[i] = p->v[i] - fpred_dot(p->v, p->up) * p->up[i];
        want[i] = p->have_want ? p->want[i] : p->v_prev[i] - fpred_dot(p->v_prev, p->up) * p->up[i];
    }
    fpred_respond(target, want);
    for (unsigned i = 0; i < 3; i++) {
        e[i] = want[i] - vh[i];
    }
    const double miss = sqrt(fpred_dot(e, e)), asked = sqrt(fpred_dot(want, want)),
                 speed = sqrt(fpred_dot(vh, vh));
    memcpy(p->want, vh, sizeof(vh));
    p->have_want = 1; /* unless a wall holds it: X4's smoothed velocity (FPC+0x280) goes on behind one */
    if (asked < 0.3 || miss < 0.15 * asked + 0.15 || fpred_dot(e, target) <= 0) {
        return;
    }
    if (speed > 0.1 && fabs(fpred_dot(e, vh)) > 0.7 * miss * speed &&
        sqrt(fpred_dot(p->v, p->v)) > 0.85 * asked) {
        return; /* a slope or stairs take it: slower over the floor */
    }
    for (unsigned i = 0; i < 3; i++) {
        e[i] /= miss;
    }
    if (!p->stuck && fpred_dot(vh, e) > 0.25 * fpred_dot(target, e)) {
        return; /* it still gets on that way: slower, no wall */
    }
    memcpy(p->want, want, sizeof(want));
    ++fpred_walls_met;
    p->wall_at = p->guard_at = n; /* its errors are not the walk's */
    unsigned at = 0;
    for (unsigned i = 0; i < FPRED_WALLS; i++) {
        double off = 0, side = 0, d[3];
        if (p->walls[i].room == p->room) {
            for (unsigned k = 0; k < 3; k++) {
                d[k] = p->pose.t[k] - p->walls[i].p[k];
                off += d[k] * p->walls[i].n[k];
            }
            for (unsigned k = 0; k < 3; k++) {
                const double q = d[k] - off * p->walls[i].n[k];
                side += q * q;
            }
            if (fpred_dot(p->walls[i].n, e) > 0.9 && fabs(off) < 0.3 &&
                side < FPRED_WALL_REACH * FPRED_WALL_REACH) {
                at = i;
                break;
            } /* the same one */
        }
        if (!p->walls[at].room) {
            continue;
        }
        if (!p->walls[i].room || p->walls[i].at < p->walls[at].at) {
            at = i;
        }
    }
    p->walls[at].room = p->room;
    p->walls[at].at = n;
    memcpy(p->walls[at].p, p->pose.t, sizeof(p->pose.t));
    memcpy(p->walls[at].n, e, sizeof(e));
}
/* A place of the path held at the room's walls. */
static void fpred_wall_clip(const fpred_slot *p, uint64_t n, double *t) {
    int held = 0;
    for (unsigned i = 0; i < FPRED_WALLS; i++) {
        if (p->walls[i].room != p->room || !p->room) {
            continue;
        }
        double d[3], s = 0, side = 0;
        for (unsigned k = 0; k < 3; k++) {
            d[k] = t[k] - p->walls[i].p[k];
            s += d[k] * p->walls[i].n[k];
        }
        if (s <= 0) {
            continue;
        }
        for (unsigned k = 0; k < 3; k++) {
            const double q = d[k] - s * p->walls[i].n[k];
            side += q * q;
        }
        if ((double)(n - p->walls[i].at) * gate_tick_dt() > FPRED_WALL_FRESH_S &&
            side > FPRED_WALL_REACH * FPRED_WALL_REACH) {
            continue;
        }
        for (unsigned k = 0; k < 3; k++) {
            t[k] -= s * p->walls[i].n[k];
        }
        held = 1;
    }
    if (held && p->slope) { /* as far up or down the floor as it gets along it */
        double d[3];
        for (unsigned k = 0; k < 3; k++) {
            d[k] = t[k] - p->pose.t[k];
        }
        const double up = fpred_dot(d, p->up);
        for (unsigned k = 0; k < 3; k++) {
            d[k] -= up * p->up[k];
        }
        const double rise = fpred_dot(d, p->grad);
        for (unsigned k = 0; k < 3; k++) {
            t[k] += (rise - up) * p->up[k];
        }
    }
}
/* Aboard something that is no station, build storage or L or XL ship (by the camera's chain above the
 * room). */
static int fpred_small_place(void) {
    int own = 0;
    for (unsigned i = 3; i < rdisp_cam.count && i < RDISP_CHAIN_MAX && image; i++) {
        unsigned char *const key = rdisp_entry_key(rdisp_cam.bytes, i);
        uintptr_t vt = 0;
        if (!key || !sample_read(key, &vt, 8) || vt < (uintptr_t)image || vt >= (uintptr_t)X4P(0x6fa9000u)) {
            continue;
        }
        if (rdisp_reach_of((uint32_t)(X4R(vt))) > 0) {
            return 0;
        }
        own = 1;
    }
    return own;
}
