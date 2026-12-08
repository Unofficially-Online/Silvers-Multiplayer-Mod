/* Own predict, part: display smoothing, the engine reads, the position lead's cap and a path of
 * poses. */

/* ---- Display smoothing ---- */

/* What of a jump exceeds its band (a smaller jump is shown at once: no lag from a small steady
 * misprediction). */
static void opred_shrink(double v[3], double band) {
    double n = sqrt(predict_dot3(v, v)), k = n > band ? (n - band) / n : 0.0;
    for (unsigned i = 0; i < 3; i++) {
        v[i] *= k;
    }
}
/* C = lambda (C + the jump's excess over the bands); dropped beyond the snap bounds (1 = snapped). */
static int opred_smooth(predict_offset *c, const predict_pose *continuation, const predict_pose *next,
                        double lambda, double snap_position, double band_position, double band_angle) {
    double e[9], w[3], d[3];
    predict_mul_transposed(continuation->r, next->r, e);
    predict_log(e, w);
    for (unsigned i = 0; i < 3; i++) {
        d[i] = continuation->p[i] - next->p[i];
    }
    opred_shrink(d, band_position);
    opred_shrink(w, band_angle);
    for (unsigned i = 0; i < 3; i++) {
        c->p[i] = lambda * (c->p[i] + d[i]);
        c->r[i] = lambda * (c->r[i] + w[i]);
    }
    if (!(sqrt(predict_dot3(c->p, c->p)) <= snap_position) ||
        !(sqrt(predict_dot3(c->r, c->r)) <= OPRED_SNAP_ANGLE)) {
        memset(c, 0, sizeof(*c));
        return 1;
    }
    return 0;
}
static void opred_stat_add(opred_stat *s, double value, const double *edges) {
    if (!isfinite(value)) {
        return;
    }
    unsigned b = 0;
    if (edges) {
        while (b < OPRED_BUCKETS - 1 && value >= edges[b]) {
            ++b;
        }
    }
    ++s->n;
    s->sum += value;
    s->sq += value * value;
    if (value > s->max) {
        s->max = value;
    }
    ++s->bucket[b];
}

/* ---- Engine reads (MoveWorker, slot 6) ---- */

/* The store offset of an image address in a slot's store (players/slots/pilot_slots.h order), or -1. */
static int opred_store_offset(unsigned address, unsigned size) {
    unsigned n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (r->base != VPL_BASE_IMAGE || !(PSLOT_CLASSES >> r->cls & 1u)) {
            continue;
        }
        if (address >= r->offset && address + size <= r->offset + r->size) {
            return (int)(n + address - r->offset);
        }
        n += r->size;
    }
    return -1;
}
static int opred_bank_read(unsigned slot, unsigned address, void *out, unsigned size) {
    if (slot == 1) {
        return pnat_base && read_local(X4B(pnat_base, address), out, size);
    }
    if (slot < 2 || slot > PILOT_SLOTS || !pslots[slot].seated) {
        return 0;
    }
    int at = opred_store_offset(address, size);
    if (at < 0 || (unsigned)at + size > VPL_BLOCK_MAX) {
        return 0;
    }
    memcpy(out, pslots[slot].store + at, size);
    return 1;
}
/* 1 while the slot's autopilot flies, 0 not, 2 unread. */
static unsigned opred_autopilot(unsigned slot) {
    uint64_t target = 0;
    return opred_bank_read(slot, OPRED_BANK_AUTOPILOT, &target, 8) ? target != 0 : 2u;
}
/* The slot's processed channels after this tick's update and its flight control. */
static int opred_controls(unsigned slot, double u[OPRED_CHANNELS], unsigned *flight) {
    float rot[3], throttle, linear[3];
    unsigned char on = 0;
    if (!opred_bank_read(slot, OPRED_BANK_ROT, rot, sizeof(rot)) ||
        !opred_bank_read(slot, OPRED_BANK_THROTTLE, &throttle, 4) ||
        !opred_bank_read(slot, OPRED_BANK_LINEAR, linear, sizeof(linear)) ||
        !opred_bank_read(slot, OPRED_BANK_FLIGHT, &on, 1)) {
        return 0;
    }
    u[0] = rot[0];
    u[1] = rot[1];
    u[2] = rot[2];
    u[3] = throttle;
    u[4] = linear[0];
    u[5] = linear[1];
    u[6] = linear[2];
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (!isfinite(u[c])) {
            return 0;
        }
    }
    *flight = on != 0;
    return 1;
}
/* The published pose block [A] of a component: its parent (cached = live), the block's address and
 * its first 16 floats. */
static int opred_view(unsigned char *object, unsigned char **parent, unsigned char *volatile **at,
                      unsigned char **block, float pose[16]) {
    unsigned index = 2;
    unsigned char *cached = NULL, *live = NULL, *b = NULL;
    if (!object || !read_local(X4P(PREDICT_VIEW_INDEX), &index, 4) || index > 1) {
        return 0;
    }
    unsigned char *vc = object + PREDICT_VIEW_CACHE + index * PREDICT_VIEW_STRIDE;
    if (!read_local(vc, &cached, 8) || !read_local(object + 0x70, &live, 8) || !cached || cached != live ||
        !read_local(vc + PREDICT_VIEW_BLOCK, &b, 8) || !b || !read_local(b, pose, 16 * sizeof(float))) {
        return 0;
    }
    *parent = live;
    *block = b;
    if (at) {
        *at = (unsigned char *volatile *)(vc + PREDICT_VIEW_BLOCK);
    }
    return 1;
}
static void opred_floats(const predict_pose *pose, float out[12]) {
    predict_floats(pose, out);
}
static int opred_same(const float block[16], const float xyz[12]) {
    double deviation[2];
    predict_view_deviation(block, xyz, deviation);
    return deviation[0] <= OPRED_SAME_POSITION && deviation[1] <= OPRED_SAME_ROTATION;
}

/* ---- The position lead's cap ---- */

/* The next cap: free, it follows the lead (a step above it, so the lead is not shortened); near, it comes
 * down to OPRED_LEAD_POSITION; either way by half a step of the ship's own motion per step,
 * OPRED_CAP_STEP_MIN at least. */
static double opred_cap_step(double cap, double lead, int free, double step) {
    double move = 0.5 * (isfinite(step) && step > 0 ? step : 0.0);
    if (move < OPRED_CAP_STEP_MIN) {
        move = OPRED_CAP_STEP_MIN;
    }
    if (!isfinite(cap)) {
        cap = OPRED_LEAD_POSITION;
    }
    if (free) {
        double top = (isfinite(lead) && lead > 0 ? lead : 0.0) + move;
        cap += move;
        if (cap > top) {
            cap = top;
        }
        if (cap < OPRED_LEAD_POSITION) {
            cap = OPRED_LEAD_POSITION;
        }
    } else {
        cap -= move;
        if (cap < OPRED_LEAD_POSITION) {
            cap = OPRED_LEAD_POSITION;
        }
    }
    return cap;
}
/* The shown pose's position at most cap from the simulated one (the turn untouched); 1 when it was shortened.
 * */
static int opred_cap_apply(predict_pose *shown, const predict_pose *sim, double cap) {
    double d[3], n = 0;
    for (unsigned i = 0; i < 3; i++) {
        d[i] = shown->p[i] - sim->p[i];
        n += d[i] * d[i];
    }
    n = sqrt(n);
    if (!(n > cap) || !isfinite(cap) || cap < 0) {
        return 0;
    }
    const double k = cap / n;
    for (unsigned i = 0; i < 3; i++) {
        shown->p[i] = sim->p[i] + d[i] * k;
    }
    return 1;
}

/* ---- A path of poses, one per step ---- */

/* The pose `steps` (>= 0, fractional) along path[0..count-1] from base, and the rates there; past its end the
 * last step's go on. */
static void opred_along(const predict_pose *base, const predict_pose *path, unsigned count, double steps,
                        predict_pose *out, double rates[OPRED_AXES]) {
    unsigned k = steps > 0 ? (unsigned)ceil(steps - 1e-9) : 1u;
    if (k < 1) {
        k = 1;
    }
    if (k > count) {
        k = count;
    }
    const predict_pose *from = k > 1 ? &path[k - 2] : base;
    predict_rates(from, &path[k - 1], PREDICT_DT, rates);
    const double part = steps - (double)(k - 1);
    *out = fabs(part - 1.0) < 1e-9 ? path[k - 1] : *from;
    if (fabs(part - 1.0) >= 1e-9 && part > 0) {
        predict_advance(out, rates, part * PREDICT_DT);
    }
}
