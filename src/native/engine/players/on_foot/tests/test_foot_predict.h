/* Foot predict tests (synthetic): a walker of the test's own with X4's 9.00 walking rules, stepped as the gate
 * steps the engine (the record at path_release, the camera's refill before or after the walking update).
 * Its rules: the mouse added straight, key turns with a limited acceleration, the pitch clamped; walk, back,
 * strafe, run, slow walk, crouch, both axes; X4's speeds and response; a ramp floor.
 * Checked: once the model is ready, the frame drawn at step T is the walker's camera at T + h within a
 * centimetre and a few milliradians; a key shows in its own step's frame; the lag is found; no prediction
 * across a room change, a placement or a seated spell; observe draws nothing; slots 1, 2, 3 and 8; rows and
 * status. End to end through stage 2 (presentation/render/render_display.h): the bank's entries are drawn at
 * the predicted camera, entry 1 is kept, everything is put back. */
#define TFPD_DELAY 4u
#define TFPD_KM_YAW 0.004
#define TFPD_KM_PITCH -0.003
#define TFPD_KT 1.6 /* key turn rate, rad/s */
#define TFPD_AT 6.0 /* its acceleration limit */
#define TFPD_PITCH 1.35
#define TFPD_TICKS 2200u
#define TFPD_TELEPORT 1750u
#define TFPD_SEATED 1850u
#define TFPD_PLACED 1960u
#define TFPD_WALL 1560u /* walking into a wall: the walker stands still for 30 ticks with its key held */
#define TFPD_PUSH 1615u /* something carries the walker at 7 m/s for 10 ticks, no key held */
typedef struct {
    unsigned char key[12], run, tapped;
    uint64_t tap;
    float mouse[2];
    double yaw, pitch, rate[2], p[3], v[3], eye;
    int room;
} tfpd_walker;
static tfpd_walker tfpd_w;
static double tfpd_hz = 30.0, tfpd_wall_x = 1e9; /* steps a second; a wall at x (none) */
static unsigned tfpd_slot, tfpd_lag;
static unsigned char tfpd_rooms[2][16], tfpd_anchor[16];
static rdisp_xf tfpd_pub[256];
static int tfpd_pub_room[256]; /* the camera the refill published at tick t (by t % 256) */
static rdisp_xf tfpd_shown[256];
static int tfpd_shown_ok[256];
static double tfpd_floor(double z) {
    return z <= 2.0 ? 0.0 : z <= 200.0 ? 0.25 * (z - 2.0) : 49.5;
} /* a ramp along z, the walk's way */
/* The walker's own fold of a record (X4's handlers, written apart from fpred_fold). */
static void tfpd_apply(tfpd_walker *w, const pstk_record *r, uint64_t t) {
    w->mouse[0] = w->mouse[1] = 0;
    for (unsigned i = 0; i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        if (e->kind == PSTK_RANGE && (e->id == 7 || e->id == 8)) {
            memcpy(&w->mouse[e->id - 7], &e->value, 4);
            continue;
        }
        if (e->kind == PSTK_ACTION && e->id == 0xdc) {
            w->run ^= 1;
            continue;
        }
        if (e->kind != PSTK_STATE) {
            continue;
        }
        unsigned k = e->id == 0x57 ? 11u : e->id - 0x1au;
        if (k > 11) {
            continue;
        }
        if (e->value && e->id == 0x1a) {
            if (w->tapped && (double)(t - w->tap) / tfpd_hz < 0.4 - 1e-9) {
                w->run = 1;
            }
            w->tap = t;
            w->tapped = 1;
        }
        if (e->value && e->id == 0x57) {
            w->run = 1;
        }
        w->key[k] = e->value != 0;
    }
}
static void tfpd_axes(const tfpd_walker *w, double fh[3], double right[3]) {
    fh[0] = sin(w->yaw);
    fh[1] = 0;
    fh[2] = cos(w->yaw);
    right[0] = cos(w->yaw);
    right[1] = 0;
    right[2] = -sin(w->yaw);
}
/* One walking update: the look, then the walk in the new heading, the eye over the floor. */
static double tfpd_speed_k = 1.0; /* the walk's speeds against X4's own */

static void tfpd_update(tfpd_walker *w) {
    const double dt = 1.0 / tfpd_hz;
    const double turn = (double)w->key[3] - (double)w->key[2], look = (double)w->key[4] - (double)w->key[5];
    for (unsigned a = 0; a < 2; a++) {
        double d = TFPD_KT * (a ? look : turn) - w->rate[a];
        if (d > TFPD_AT * dt) {
            d = TFPD_AT * dt;
        }
        if (d < -TFPD_AT * dt) {
            d = -TFPD_AT * dt;
        }
        w->rate[a] += d;
    }
    w->yaw += TFPD_KM_YAW * w->mouse[0] + w->rate[0] * dt;
    w->pitch += TFPD_KM_PITCH * w->mouse[1] + w->rate[1] * dt;
    if (w->pitch > TFPD_PITCH) {
        w->pitch = TFPD_PITCH;
    }
    if (w->pitch < -TFPD_PITCH) {
        w->pitch = -TFPD_PITCH;
    }
    const int fk = w->key[0] || w->key[11], bk = w->key[1];
    const double fwd = fk && !bk ? 1 : bk && !fk ? -1 : 0, strafe = (double)w->key[7] - (double)w->key[6];
    if (fwd <= 0) {
        w->run = 0;
    }
    double sf = (fwd > 0 && w->run ? 8.0 : 4.0) * tfpd_speed_k, ss = 2.0 * tfpd_speed_k;
    if (w->key[9]) {
        sf *= 0.5;
        ss *= 0.5;
    }
    if (w->key[8]) {
        sf *= 0.5;
        ss *= 0.5;
    }
    double fh[3], right[3], target[3], e[3];
    tfpd_axes(w, fh, right);
    for (unsigned i = 0; i < 3; i++) {
        target[i] = fwd * sf * fh[i] + strafe * ss * right[i];
        e[i] = (10.0 * dt < 1.0 ? 10.0 * dt : 1.0) * (target[i] - w->v[i]);
    }
    for (unsigned i = 0; i < 3; i += 2) {
        w->v[i] += e[i];
        w->p[i] += w->v[i] * dt;
    }
    if (w->p[0] > tfpd_wall_x) {
        w->p[0] = tfpd_wall_x;
        w->v[0] = 0;
    }
    double eye = (w->key[8] ? 1.2 : 1.7) - w->eye;
    if (eye > 1.2 * dt) {
        eye = 1.2 * dt;
    }
    if (eye < -1.2 * dt) {
        eye = -1.2 * dt;
    }
    w->eye += eye;
    w->p[1] = tfpd_floor(w->p[2]) + w->eye;
}
static void tfpd_camera(const tfpd_walker *w, rdisp_xf *x) {
    double fh[3], right[3];
    tfpd_axes(w, fh, right);
    const double c = cos(w->pitch), s = sin(w->pitch);
    for (unsigned i = 0; i < 3; i++) {
        x->r[i] = right[i];
        x->r[3 + i] = -s * fh[i] + c * (i == 1);
        x->r[6 + i] = c * fh[i] + s * (i == 1);
        x->t[i] = w->p[i];
    }
}
/* The input captured at tick c: the mouse every tick, key edges by the plan. */
static int tfpd_pulses; /* the walk of key turns as X4 has them on foot: short presses only, no mouse */
static void tfpd_script(uint64_t c, pstk_record *r) {
    memset(r, 0, sizeof(*r));
    r->capture16 = (uint16_t)c;
    if (tfpd_pulses) { /* forward from 40; from 200 a press every 23 ticks, 2 to 6 ticks long, left and right in turn */
        unsigned ids[2], values[2], n = 0;
        if (c == 40) {
            ids[n] = 0x1a;
            values[n++] = 1;
        }
        if (c >= 200 && c < 1150) {
            const uint64_t k = c / 23, at = k * 23, len = 2 + k % 5;
            const unsigned key = k % 2 ? 0x1c : 0x1d;
            if (c == at) {
                ids[n] = key;
                values[n++] = 1;
            }
            if (c == at + len) {
                ids[n] = key;
                values[n++] = 0;
            }
        }
        for (unsigned i = 0; i < n; i++) {
            pstk_event *e = &r->events[r->count++];
            e->kind = 1;
            e->id = (uint16_t)ids[i];
            e->value = values[i];
        }
        return;
    }
    if (c >= 20) {
        float yaw = (float)(3.0 * sin((double)c * 0.07)),
              pitch = c >= 60 && c < 1800 ? (float)(2.0 * sin((double)c * 0.045)) : 0.0f;
        pstk_event *e = &r->events[r->count++];
        e->kind = PSTK_RANGE;
        e->id = 7;
        memcpy(&e->value, &yaw, 4);
        if (pitch != 0) {
            e = &r->events[r->count++];
            e->kind = PSTK_RANGE;
            e->id = 8;
            memcpy(&e->value, &pitch, 4);
        }
    }
    static const struct {
        uint64_t at;
        unsigned kind, id, value;
    } plan[] = {{40, 1, 0x1a, 1},   {100, 1, 0x1d, 1},  {115, 1, 0x1d, 0},  {140, 1, 0x1a, 0},
                {170, 1, 0x1b, 1},  {230, 1, 0x1b, 0},  {260, 1, 0x21, 1},  {330, 1, 0x21, 0},
                {360, 1, 0x20, 1},  {380, 1, 0x1a, 1},  {450, 1, 0x20, 0},  {470, 1, 0x1a, 0},
                {500, 1, 0x1a, 1},  {506, 1, 0x1a, 0},  {509, 1, 0x1a, 1},  {600, 1, 0x1a, 0},
                {630, 1, 0x23, 1},  {640, 1, 0x1a, 1},  {720, 1, 0x1a, 0},  {730, 1, 0x23, 0},
                {760, 1, 0x22, 1},  {770, 1, 0x1a, 1},  {850, 1, 0x1a, 0},  {860, 1, 0x22, 0},
                {900, 1, 0x1d, 1},  {920, 1, 0x1d, 0},  {940, 1, 0x1c, 1},  {960, 1, 0x1c, 0},
                {1000, 1, 0x1e, 1}, {1030, 1, 0x1e, 0}, {1060, 1, 0x57, 1}, {1110, 1, 0x1d, 1},
                {1113, 1, 0x1d, 0}, {1125, 1, 0x1c, 1}, {1131, 1, 0x1c, 0}, {1150, 1, 0x57, 0},
                {1180, 1, 0x1a, 1}, {1200, 0, 0xdc, 0}, {1240, 1, 0x1d, 1}, {1242, 1, 0x1d, 0},
                {1255, 1, 0x1c, 1}, {1260, 1, 0x1c, 0}, {1280, 1, 0x1a, 0}, {1300, 1, 0x1a, 1},
                {1340, 1, 0x21, 1}, {1380, 1, 0x21, 0}, {1420, 1, 0x1a, 0}, {1450, 1, 0x1b, 1},
                {1500, 1, 0x1b, 0}, {1520, 1, 0x1a, 1}, {1600, 1, 0x1a, 0}, {1640, 1, 0x20, 1},
                {1700, 1, 0x20, 0}, {1780, 1, 0x1a, 1}, {1830, 1, 0x1a, 0}, {1900, 1, 0x1a, 1},
                {1990, 1, 0x1a, 0}, {2050, 1, 0x21, 1}, {2120, 1, 0x21, 0}};
    for (unsigned i = 0; i < sizeof(plan) / sizeof(*plan); i++) {
        if (plan[i].at != c) {
            continue;
        }
        pstk_event *e = &r->events[r->count++];
        e->kind = (unsigned char)plan[i].kind;
        e->id = (uint16_t)plan[i].id;
        e->value = plan[i].value;
    }
}
static void tfpd_stage(uint64_t c, const pstk_record *r) {
    unsigned char bytes[PSTK_BYTES_MAX];
    const unsigned n = pstk_encode(r, bytes);
    pstk_local *l = &pstk_locals[c % PSTK_RING];
    memset(l, 0, sizeof(*l));
    l->capture = c;
    l->apply = c + TFPD_DELAY;
    l->length = n;
    l->used = 1;
    memcpy(l->bytes, bytes, n);
    pstk_staged *e = &pstk_ring[tfpd_slot - 1][(c + TFPD_DELAY) % PSTK_RING];
    memset(e, 0, sizeof(*e));
    e->tick = c + TFPD_DELAY;
    e->length = n;
    memcpy(e->bytes, bytes, n);
    e->present = 1;
}
static void tfpd_capture(uint64_t c) {
    pstk_record r;
    tfpd_script(c, &r);
    tfpd_stage(c, &r);
}
static void tfpd_reset(unsigned slot, unsigned lag, int mode) {
    memset(&tfpd_w, 0, sizeof(tfpd_w));
    tfpd_w.p[0] = -6;
    tfpd_w.p[2] = 1;
    tfpd_w.eye = 1.7;
    tfpd_w.p[1] = 1.7;
    tfpd_slot = slot;
    tfpd_lag = lag;
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    memset(tfpd_shown_ok, 0, sizeof(tfpd_shown_ok));
    pilot_delay = TFPD_DELAY;
    pstk_capture_slot = slot;
    gate_tick_hz = (unsigned)tfpd_hz;
    fpred_armed = 0;
    fpred_mode = FPRED_OFF;
    rdisp_camera_mode = RDISP_EXTRAPOLATE;
    assert(fpred_arm(mode, 0) && fpred_armed && fpred_mode == mode);
}
/* What a frame of this step would show (present or not). */
static void tfpd_eval(double s, rdisp_xf *x) {
    fpred_eval(&fpred_slots[tfpd_slot], s, s, x);
}
/* One tick T as the gate runs it; walking: the slot walks this tick; publish: the camera from the walker (else from xf). */
static void tfpd_tick(uint64_t T, int walking) {
    pstk_staged *e = &pstk_ring[tfpd_slot - 1][T % PSTK_RING];
    pstk_record r;
    if (e->present && e->tick == T) {
        assert(pstk_decode(e->bytes, e->length, &r));
        tfpd_apply(&tfpd_w, &r, T);
        e->present = 0;
    } else {
        memset(&r, 0, sizeof(r));
        tfpd_apply(&tfpd_w, &r, T);
    }
    if (T == TFPD_TELEPORT) {
        tfpd_w.room = 1;
        tfpd_w.p[0] = -20;
        tfpd_w.p[2] = 5;
        tfpd_w.p[1] = tfpd_floor(5) + tfpd_w.eye;
    }
    if (T == TFPD_PLACED) {
        tfpd_w.p[0] -= 3.0;
    }
    rdisp_xf cam;
    rdisp_identity(&cam);
    if (tfpd_lag) {
        tfpd_camera(&tfpd_w, &cam);
    }
    const double px = tfpd_w.p[0], pz = tfpd_w.p[2];
    tfpd_update(&tfpd_w);
    if (T >= TFPD_WALL && T < TFPD_WALL + 30) {
        tfpd_w.p[0] = px;
        tfpd_w.p[2] = pz;
        tfpd_w.v[0] = tfpd_w.v[2] = 0;
        tfpd_w.p[1] = tfpd_floor(pz) + tfpd_w.eye;
    }
    if (T >= TFPD_PUSH && T < TFPD_PUSH + 10) {
        tfpd_w.p[0] += 7.0 / 30.0;
    }
    if (!tfpd_lag) {
        tfpd_camera(&tfpd_w, &cam);
    }
    tfpd_pub[T % 256] = cam;
    tfpd_pub_room[T % 256] = tfpd_w.room;
    tfpd_capture(T);
    stats.issued = T;
    rdisp_s_camera = rdisp_s_time = 0;
    fpred_sample(walking ? tfpd_anchor : NULL, walking ? tfpd_rooms[tfpd_w.room] : NULL,
                 walking ? &cam : NULL, 0, walking ? 0 : -1);
    fpred_frame(0, 0);
    tfpd_shown_ok[T % 256] = fpred_slots[tfpd_slot].path_valid && fpred_slots[tfpd_slot].path_tick == T;
    if (tfpd_shown_ok[T % 256]) {
        tfpd_eval(0, &tfpd_shown[T % 256]);
    }
    fpred_frame(0.5, 0.5);
}
typedef struct {
    double n, sum_m, max_m, sum_rad, max_rad, late_m, late_rad;
    uint64_t max_m_at, max_rad_at;
} tfpd_errors;
/* The frame drawn at step T-h against the walker's camera at T (h = d + lag; the view's direction at T-1: it is drawn one step
 * before the place), and the simulated camera at T-h (no prediction). */
static void tfpd_measure(uint64_t T, unsigned h, tfpd_errors *x) {
    if (T < h + 1 || !tfpd_shown_ok[(T - h) % 256] ||
        tfpd_pub_room[(T - h) % 256] != tfpd_pub_room[T % 256]) {
        return;
    }
    const rdisp_xf *a = &tfpd_shown[(T - h) % 256], *b = &tfpd_pub[T % 256], *late = &tfpd_pub[(T - h) % 256];
    const double m = fpred_distance(a->t, b->t), rad = predict_angle(a->r, tfpd_pub[(T - 1) % 256].r);
    x->n += 1;
    x->sum_m += m;
    x->sum_rad += rad;
    if (m > x->max_m) {
        x->max_m = m;
        x->max_m_at = T;
    }
    if (rad > x->max_rad) {
        x->max_rad = rad;
        x->max_rad_at = T;
    }
#ifdef TFPD_DEBUG
    if (m > 0.03 || rad > 0.01) {
        printf("  T=%llu err %.1f mm %.2f mrad lead %.2f\n", (unsigned long long)T, 1000 * m, 1000 * rad,
               fpred_slots[tfpd_slot].lead);
    }
#endif
    x->late_m += fpred_distance(late->t, b->t);
    x->late_rad += predict_angle(late->r, b->r);
}
static void tfpd_scenario(unsigned slot) {
    tfpd_reset(slot, 1, FPRED_PRESENT);
    tfpd_errors steady = {0}, late_phase = {0}, pushed = {0};
    int resets_ok = 1, odd_unready = 0;
    double wall_after = 0, push_worse = 0;
    for (uint64_t T = 1; T <= TFPD_TICKS; T++) {
        const int walking = !(T >= TFPD_SEATED && T < TFPD_SEATED + 30);
        tfpd_tick(T, walking);
        const fpred_slot *p = &fpred_slots[slot];
        /* After the learning: every step of walking, mouse look and keys, except the crouch's eye going down and up (not
         * predicted) and the first look up into the pitch's limit (the limit is learned when it is first reached). */
        const int odd =
                (T >= TFPD_WALL - 5 && T < TFPD_PUSH + 45); /* the wall and the push: not the walk's */
        if (odd && !p->ready_p) {
            odd_unready = 1; /* nor do they cost the walk its readiness */
        }
        if (T >= 560 && T < 1700 && !(T >= 760 && T < 900) && !(T >= 1000 && T < 1060) && !odd) {
            tfpd_measure(T, TFPD_DELAY + 1, &steady);
        }
        if (T >= 1300 && T < 1700 && !odd) {
            tfpd_measure(T, TFPD_DELAY + 1, &late_phase);
        }
        /* Against the wall: once the guard holds, the frame shows where the walker stands (the run ahead eased away). */
        if (T >= TFPD_WALL + 20 && T < TFPD_WALL + 30) {
            tfpd_errors x = {0};
            tfpd_measure(T, TFPD_DELAY + 1, &x);
            if (x.n && x.max_m > wall_after) {
                wall_after = x.max_m;
            }
        }
        /* Carried: never worse than the frame without the prediction (beyond the first step that shows it). */
        if (T >= TFPD_PUSH + TFPD_DELAY + 12 &&
            T < TFPD_PUSH + 24) { /* past the easing of the step that found it */
            tfpd_errors x = {0};
            tfpd_measure(T, TFPD_DELAY + 1, &x);
            if (x.n && x.max_m - x.late_m > push_worse) {
                push_worse = x.max_m - x.late_m;
            }
            tfpd_measure(T, TFPD_DELAY + 1, &pushed);
        }
        /* The latency from here on (the model ready): a movement key from standing still. */
        if (T == 480) {
            memset(fpred_lat_n, 0, sizeof(fpred_lat_n));
            memset(fpred_lat_ms, 0, sizeof(fpred_lat_ms));
            memset(fpred_lat_ticks, 0, sizeof(fpred_lat_ticks));
            fpred_lat_open = 0;
        }
        /* No prediction across a transporter (another room), a seated spell or a placement: the lead from 0 again. */
        if (T == TFPD_TELEPORT && !(fpred_resets[FPRED_RESET_ROOM] == 1 && p->lead == 0 && !fpred_leads())) {
            resets_ok = 0;
            printf("teleport: lead %.2f\n", p->lead);
        }
        if (T == TFPD_TELEPORT + 3 && p->lead != 1.5) {
            resets_ok = 0;
            printf("teleport+3: lead %.2f\n", p->lead);
        }
        if (T == TFPD_SEATED + 1 &&
            !(!p->path_valid && !fpred_leads() && fpred_resets[FPRED_RESET_WALK] == 1)) {
            resets_ok = 0;
            puts("seated");
        }
        if (T == TFPD_PLACED && !(fpred_resets[FPRED_RESET_STEP] == 1 && p->lead == 0)) {
            resets_ok = 0;
            printf("placed: steps %llu lead %.2f\n", (unsigned long long)fpred_resets[FPRED_RESET_STEP],
                   p->lead);
        }
    }
    const fpred_slot *p = &fpred_slots[slot];
    printf("foot predict slot %u: steady n=%.0f mean %.2f mm (max %.1f) %.3f mrad (max %.2f); without %.0f mm %.1f mrad; corrections %.2f mm %.3f mrad "
           "(n=%llu, snaps %llu); ramp n=%.0f mean %.2f mm; latency disp %.2f ticks sim %.2f ticks (n=%llu/%llu)\n",
           slot, steady.n, 1000 * steady.sum_m / steady.n, 1000 * steady.max_m,
           1000 * steady.sum_rad / steady.n, 1000 * steady.max_rad, 1000 * steady.late_m / steady.n,
           1000 * steady.late_rad / steady.n, 1000 * fpred_corr_m_sum / (double)fpred_corr_n,
           1000 * fpred_corr_rad_sum / (double)fpred_corr_n, (unsigned long long)fpred_corr_n,
           (unsigned long long)fpred_snaps, late_phase.n, 1000 * late_phase.sum_m / late_phase.n,
           fpred_lat_ticks[0] / (double)fpred_lat_n[0], fpred_lat_ticks[1] / (double)fpred_lat_n[1],
           (unsigned long long)fpred_lat_n[0], (unsigned long long)fpred_lat_n[1]);
    printf("  lag %u switches %llu ready %d%d lead %.2f h %u; mouse %.6f %.6f rate %.4f %.4f acc %.3f,%.3f; speeds %.4f %.4f %.4f x run %.4f slow %.4f "
           "crouch %.4f both %.4f; response k %.4f; pitch_max %.4f; err %.4f/%.4f m %.5f/%.5f rad; z %.1f; max at %llu/%llu\n",
           p->lag, (unsigned long long)fpred_lag_switches, p->ready_p, p->ready_a, p->lead, p->h,
           fpred_mouse_gain(p, 0), fpred_mouse_gain(p, 1), fpred_fit_gain(&p->rate[0]),
           fpred_fit_gain(&p->rate[1]), p->rate_acc[0], p->rate_acc[1], exp(p->theta[0]), exp(p->theta[1]),
           exp(p->theta[2]), exp(p->theta[3]), exp(p->theta[4]), exp(p->theta[5]), exp(p->theta[6]),
           fpred_response(), p->pitch_max, p->err_p.model, p->err_p.hold, p->err_a.model, p->err_a.hold,
           tfpd_w.p[2], (unsigned long long)steady.max_m_at, (unsigned long long)steady.max_rad_at);
    printf("  turn table on %.3f %.3f %.3f (n %.0f) off %.3f %.3f %.3f (n %.0f); guards seat %llu stuck %llu pushed %llu; eased %llu; wall %.1f mm; "
           "pushed %.0f mm (without %.0f mm, worse by %.1f mm)\n",
           p->turn_on[0][0], p->turn_on[0][3], p->turn_on[0][8], p->turn_on_n[0][0], p->turn_off[0][0],
           p->turn_off[0][3], p->turn_off[0][8], p->turn_off_n[0][0], (unsigned long long)fpred_guards[0],
           (unsigned long long)fpred_guards[1], (unsigned long long)fpred_guards[2],
           (unsigned long long)fpred_eased, 1000 * wall_after,
           1000 * pushed.sum_m / (pushed.n ? pushed.n : 1), 1000 * pushed.late_m / (pushed.n ? pushed.n : 1),
           1000 * push_worse);
    assert(resets_ok);
    /* The key turn's response as the walker has it: 6 rad/s^2 from rest up to 1.6 rad/s. */
    assert(fabs(p->turn_on[0][0] - 0.2) < 0.01 && fabs(p->turn_on[0][3] - 0.8) < 0.01 &&
           fabs(p->turn_on[0][8] - TFPD_KT) < 0.01 && p->turn_on_n[0][0] >= 4);
    assert(fabs(p->turn_off[0][0] - 0.2) < 0.01 && fabs(p->turn_off[0][3] - 0.8) < 0.01 &&
           p->turn_off_n[0][0] >= 4);
    assert(fpred_guards[0] == 2 && fpred_guards[1] >= 1 && fpred_guards[2] >= 1 && wall_after < 0.03 &&
           pushed.n >= 8 && push_worse < 0.02 && !odd_unready);
    assert(p->lag == 1 && !fpred_lag_switches && p->ready_p && p->ready_a &&
           p->lead == (double)(TFPD_DELAY + 1) && p->h == TFPD_DELAY + 1);
    assert(fabs(fpred_mouse_gain(p, 0) - TFPD_KM_YAW) < 1e-6 &&
           fabs(fpred_mouse_gain(p, 1) - TFPD_KM_PITCH) < 1e-6);
    assert(fabs(exp(p->theta[0]) - 4) < 0.05 && fabs(exp(p->theta[1]) - 4) < 0.05 &&
           fabs(exp(p->theta[2]) - 2) < 0.03);
    assert(fabs(exp(p->theta[3]) - 2) < 0.05 && fabs(exp(p->theta[4]) - 0.5) < 0.02 &&
           fabs(exp(p->theta[6]) - 1) < 0.03);
    assert(fabs(fpred_response() - 10.0 / 30.0) < 1e-9 && fabs(fpred_fit_gain(&p->rate[0]) - TFPD_KT) < 0.02);
    assert(steady.n > 800 && steady.sum_m / steady.n < 0.01 && steady.sum_rad / steady.n < 0.002 &&
           steady.max_rad < 0.02);
    assert(steady.late_m / steady.n > 10 * steady.sum_m / steady.n &&
           steady.late_rad / steady.n > 10 * steady.sum_rad / steady.n);
    assert(late_phase.n > 250 && late_phase.sum_m / late_phase.n < 0.01); /* the ramp floor */
    assert(fpred_corr_n > 1000 && fpred_corr_m_sum / (double)fpred_corr_n < 0.01 &&
           fpred_corr_rad_sum / (double)fpred_corr_n < 0.002 && !fpred_snaps);
    /* A key from standing still: the shown camera moves in the step that captured it, the simulated one d+1 steps later. */
    assert(fpred_lat_n[0] >= 4 && fpred_lat_n[1] >= 4 && fpred_lat_ticks[0] / (double)fpred_lat_n[0] < 0.5);
    assert(fpred_lat_ticks[1] / (double)fpred_lat_n[1] >= (double)TFPD_DELAY);
}
static void tfpd_lag_zero(void) {
    tfpd_reset(1, 0, FPRED_PRESENT);
    tfpd_errors steady = {0};
    for (uint64_t T = 1; T <= 1500; T++) {
        tfpd_tick(T, 1);
        if (T >= 700 && T < 1500 && !(T >= 760 && T < 900) && !(T >= 1000 && T < 1060)) {
            tfpd_measure(T, TFPD_DELAY, &steady);
        }
    }
    const fpred_slot *p = &fpred_slots[1];
    printf("foot predict lag 0: steady n=%.0f mean %.2f mm (max %.1f at %llu) %.3f mrad (max %.2f at %llu); lag %u switches %llu ready %d%d h %u lead %.2f%c",
           steady.n, 1000 * steady.sum_m / steady.n, 1000 * steady.max_m, (unsigned long long)steady.max_m_at,
           1000 * steady.sum_rad / steady.n, 1000 * steady.max_rad, (unsigned long long)steady.max_rad_at,
           p->lag, (unsigned long long)fpred_lag_switches, p->ready_p, p->ready_a, p->h, p->lead, 10);
    assert(p->lag == 0 && fpred_lag_switches == 1 && p->h == TFPD_DELAY && p->ready_a && p->ready_p);
    assert(steady.n > 500 && steady.sum_m / steady.n < 0.01 && steady.sum_rad / steady.n < 0.002);
}
/* Short presses only (live 3 Dec: X4's key turns on foot never settle): the response learned tick by tick from them makes
 * the turn ready and draws it; no steady fit ever. The walk is 1.65 times X4's: learned, never taken for a
 * carry (live 4 Dec: the guard against the speed learned so far held the lead back and kept the speed from being learned). */
static void tfpd_pulse_turns(void) {
    tfpd_reset(2, 1, FPRED_PRESENT);
    tfpd_pulses = 1;
    tfpd_speed_k = 1.65;
    tfpd_errors turns = {0};
    for (uint64_t T = 1; T <= 1150; T++) {
        tfpd_tick(T, 1);
        if (T >= 600) {
            tfpd_measure(T, TFPD_DELAY + 1, &turns);
        }
    }
    tfpd_pulses = 0;
    tfpd_speed_k = 1.0;
    const fpred_slot *p = &fpred_slots[2];
    printf("foot predict short turns: n=%.0f mean %.3f mrad (max %.2f at %llu), without %.1f mrad; %.2f mm; fit moved %.0f; table on %.3f %.3f %.3f "
           "(n %.0f) off %.3f %.3f (n %.0f); ready %d%d; snaps %llu eased %llu%c",
           turns.n, 1000 * turns.sum_rad / turns.n, 1000 * turns.max_rad,
           (unsigned long long)turns.max_rad_at, 1000 * turns.late_rad / turns.n,
           1000 * turns.sum_m / turns.n, p->rate[0].moved, p->turn_on[0][0], p->turn_on[0][2],
           p->turn_on[0][5], p->turn_on_n[0][0], p->turn_off[0][0], p->turn_off[0][2], p->turn_off_n[0][0],
           p->ready_p, p->ready_a, (unsigned long long)fpred_snaps, (unsigned long long)fpred_eased, 10);
    assert(p->rate[0].moved < 3 && p->turn_on_n[0][0] >= 10 && fabs(p->turn_on[0][2] - 0.6) < 0.01 &&
           fabs(p->turn_off[0][0] - 0.2) < 0.01);
    assert(p->ready_a && p->ready_p && turns.n > 500 && turns.sum_rad / turns.n < 0.002 &&
           turns.max_rad < 0.02 && turns.late_rad > 20 * turns.sum_rad);
    assert(!fpred_snaps && turns.sum_m / turns.n < 0.03);
    printf("  fwd speed learned %.3f m/s (walker %.3f); guards seat %llu stuck %llu pushed %llu%c",
           exp(p->theta[0]), 4 * 1.65, (unsigned long long)fpred_guards[0],
           (unsigned long long)fpred_guards[1], (unsigned long long)fpred_guards[2], 10);
    assert(fabs(exp(p->theta[0]) - 4 * 1.65) < 0.15 && fpred_guards[0] == 1 && !fpred_guards[1] &&
           !fpred_guards[2] && !fpred_walls_met);
}
/* A hand's mouse (uneven from step to step, with stops and rests of 40 s): every drawn frame's yaw follows it without ever going back
 * against it, from the first step on foot, at three frames a step, whatever the model knows; X4's gain is the rule from the
 * start and stays through the rests. One-way yaw only, so a frame that goes back is the display's doing. */
static double tfpd_yaw_of(const rdisp_xf *x) {
    return atan2(x->r[6], x->r[8]);
}
static void tfpd_hand(unsigned slot) {
    tfpd_reset(slot, 1, FPRED_PRESENT);
    static const float hand[16] = {3, 41, 0, 58, 12, 0, 0, 7, 71, 2, 33, 0, 0, 0, 19, 4};
    double last = 0, worst = 0;
    int have = 0;
    unsigned drawn = 0, first_ready = 0;
    for (uint64_t T = 1; T <= 3000; T++) {
        pstk_staged *e = &pstk_ring[slot - 1][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        tfpd_pub[T % 256] = cam;
        /* the capture: the hand from the first step to 120, after a rest from 1320 to 1400, and from 2600 */
        memset(&r, 0, sizeof(r));
        r.capture16 = (uint16_t)T;
        const float yaw = T < 120 || (T >= 1320 && T < 1400) || T >= 2600 ? hand[T % 16] : 0.0f;
        if (yaw != 0) {
            pstk_event *v = &r.events[r.count++];
            v->kind = PSTK_RANGE;
            v->id = 7;
            memcpy(&v->value, &yaw, 4);
        }
        unsigned char bytes[PSTK_BYTES_MAX];
        const unsigned n = pstk_encode(&r, bytes);
        pstk_local *l = &pstk_locals[T % PSTK_RING];
        memset(l, 0, sizeof(*l));
        l->capture = T;
        l->apply = T + TFPD_DELAY;
        l->length = n;
        l->used = 1;
        memcpy(l->bytes, bytes, n);
        e = &pstk_ring[slot - 1][(T + TFPD_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = T + TFPD_DELAY;
        e->length = n;
        memcpy(e->bytes, bytes, n);
        e->present = 1;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = 0;
        fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
        const fpred_slot *p = &fpred_slots[slot];
        if (p->ready_a && !first_ready) {
            first_ready = (unsigned)T;
        }
        for (unsigned k = 0; k < 3; k++) {
            const double s = k == 0 ? 0.0 : k == 1 ? 0.4 : 0.9;
            fpred_frame(s, s);
            rdisp_xf x;
            if (fpred_leads()) {
                x = fpred_frame_pose;
                ++drawn;
            } else {
                x = cam;
                assert(T < 2 || predict_angle(cam.r, tfpd_pub[(T - 1) % 256].r) < 1e-6);
            } /* aside only while nothing turns */
            const double y = tfpd_yaw_of(&x);
            double d = have ? y - last : 0.0;
            while (d > 3.14159265358979) {
                d -= 6.28318530717959;
            }
            while (d < -3.14159265358979) {
                d += 6.28318530717959;
            }
            if (-d > worst) {
                worst = -d;
            }
            last = y;
            have = 1;
        }
        assert(fabs(fpred_mouse_gain(p, 0) - FPRED_MOUSE) < 1e-6 &&
               fabs(fpred_mouse_gain(p, 1) + FPRED_MOUSE) < 1e-6);
        if (T > 200) {
            assert(p->ready_a && p->lead == (double)(TFPD_DELAY + 1)); /* ready through the rests */
        }
    }
    printf("foot predict, a hand's mouse, slot %u: ready at step %u, %u frames drawn, worst step back %.4f mrad%c",
           slot, first_ready, drawn, 1000 * worst, 10);
    assert(worst < 1e-4 && first_ready && first_ready < 90 && drawn > 8000);
}
/* The same hand with X4's raw counters (a step's counts come in evenly over it; the record is the counts times 0.5, inverted:
 * times -0.5): once they have proved themselves the view in every frame is the walker's after every count so far, nothing
 * late, nothing back; with counters that are nothing of the record's (the last case) it is as without them. */
static int tfpd_raw_now[2];
static int tfpd_raw_read(int c[2], float sens[2]) {
    c[0] = tfpd_raw_now[0];
    c[1] = tfpd_raw_now[1];
    sens[0] = sens[1] = 0.5f;
    return 1;
}
static float tfpd_hand_at(uint64_t T) {
    static const float hand[16] = {6, 40, 0, 58, 12, 0, 0, 8, 70, 2, 32, 0, 0, 0, 18, 4};
    return T >= 150 ? hand[T % 16] : 0.0f;
}
static void tfpd_live(unsigned slot, int sign) {
    tfpd_reset(slot, 1, FPRED_PRESENT);
    fpred_raw_test = tfpd_raw_read;
    double last = 0, worst = 0, off = 0, yaw_all = 0;
    int have = 0;
    unsigned live = 0;
    for (uint64_t T = 1; T <= 900; T++) {
        pstk_staged *e = &pstk_ring[slot - 1][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        memset(&r, 0, sizeof(r));
        r.capture16 = (uint16_t)T;
        const float yaw = tfpd_hand_at(T);
        yaw_all += TFPD_KM_YAW * (double)yaw;
        if (yaw != 0) {
            pstk_event *v = &r.events[r.count++];
            v->kind = PSTK_RANGE;
            v->id = 7;
            memcpy(&v->value, &yaw, 4);
        }
        unsigned char bytes[PSTK_BYTES_MAX];
        const unsigned n = pstk_encode(&r, bytes);
        pstk_local *l = &pstk_locals[T % PSTK_RING];
        memset(l, 0, sizeof(*l));
        l->capture = T;
        l->apply = T + TFPD_DELAY;
        l->length = n;
        l->used = 1;
        memcpy(l->bytes, bytes, n);
        e = &pstk_ring[slot - 1][(T + TFPD_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = T + TFPD_DELAY;
        e->length = n;
        memcpy(e->bytes, bytes, n);
        e->present = 1;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = 0;
        fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
        const fpred_slot *p = &fpred_slots[slot];
        for (unsigned k = 0; k < 4; k++) {
            const double s = k * 0.3;
            const int counts = (int)((double)tfpd_hand_at(T + 1) / 0.5 * s);
            tfpd_raw_now[0] = sign ? sign * counts : (T / 7) % 2 ? counts : -counts;
            tfpd_raw_now[1] = 0;
            fpred_frame(s, s);
            rdisp_xf x = fpred_leads() ? fpred_frame_pose : cam;
            const double y = tfpd_yaw_of(&x);
            double d = have ? y - last : 0.0, o = y - (yaw_all + TFPD_KM_YAW * 0.5 * counts);
            while (d > 3.14159265358979) {
                d -= 6.28318530717959;
            }
            while (d < -3.14159265358979) {
                d += 6.28318530717959;
            }
            while (o > 3.14159265358979) {
                o -= 6.28318530717959;
            }
            while (o < -3.14159265358979) {
                o += 6.28318530717959;
            }
            if (T >= 150 && -d > worst) {
                worst = -d;
            }
            if (T >= 300 && p->live) {
                ++live;
                if (fabs(o) > off) {
                    off = fabs(o);
                }
            }
            last = y;
            have = 1;
        }
    }
    printf("foot predict, the mouse since the step, slot %u sign %d: live in %u of 2404 frames, worst step back %.4f mrad, off the hand by %.4f mrad at most%c",
           slot, sign, live, 1000 * worst, 1000 * off, 10);
    char text[2048];
    assert(fpred_status(text, sizeof(text)) > 0 && strstr(text, " live=") && strstr(text, " sens=0.5,0.5 "));
    fpred_raw_test = NULL;
    if (sign) {
        assert(live == 2404 && worst < 1e-4 && off < 1e-4 && fpred_raw_sign(0) == sign &&
               !fpred_raw_sign(1) && fpred_live_frames > 1000);
    } else {
        assert(!live && !fpred_live_frames && worst < 1e-4);
    }
}
/* The first walk of a session, from its first key (a live game, 6 Dec: 8 s of walking with no prediction at all): 40 steps
 * after the stand-up forward is pressed, then back, sideways, forward and sideways, a run, all in short presses: the shown camera moves
 * in the step that captured the key and stays with the walker's own a delay later, at 20, 25, 35 and 60 steps a second. */
static void tfpd_first_walk(unsigned slot, double hz) {
    tfpd_hz = hz;
    tfpd_reset(slot, 1, FPRED_PRESENT);
    tfpd_errors walk = {0};
    int shown = -1;
    rdisp_xf start;
    rdisp_identity(&start);
    static const struct {
        unsigned at, id, on;
    } plan[] = {{40, 0x1a, 1},  {54, 0x1a, 0},  {60, 0x1b, 1},  {72, 0x1b, 0},
                {80, 0x21, 1},  {95, 0x21, 0},  {100, 0x1a, 1}, {104, 0x20, 1},
                {118, 0x20, 0}, {121, 0x1a, 0}, {124, 0x57, 1}, {150, 0x57, 0},
                {160, 0x23, 1}, {165, 0x1a, 1}, {185, 0x1a, 0}, {186, 0x23, 0}};
    for (uint64_t T = 1; T <= 240; T++) {
        pstk_staged *e = &pstk_ring[slot - 1][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        tfpd_pub[T % 256] = cam;
        tfpd_pub_room[T % 256] = 0;
        memset(&r, 0, sizeof(r));
        r.capture16 = (uint16_t)T;
        for (unsigned i = 0; i < sizeof(plan) / sizeof(*plan); i++) {
            if (plan[i].at == T) {
                pstk_event *v = &r.events[r.count++];
                v->kind = PSTK_STATE;
                v->id = (uint16_t)plan[i].id;
                v->value = plan[i].on;
            }
        }
        unsigned char bytes[PSTK_BYTES_MAX];
        const unsigned n = pstk_encode(&r, bytes);
        pstk_local *l = &pstk_locals[T % PSTK_RING];
        memset(l, 0, sizeof(*l));
        l->capture = T;
        l->apply = T + TFPD_DELAY;
        l->length = n;
        l->used = 1;
        memcpy(l->bytes, bytes, n);
        e = &pstk_ring[slot - 1][(T + TFPD_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = T + TFPD_DELAY;
        e->length = n;
        memcpy(e->bytes, bytes, n);
        e->present = 1;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = 0;
        fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
        fpred_frame(0, 0);
        tfpd_shown_ok[T % 256] = fpred_slots[slot].path_valid;
        tfpd_eval(0, &tfpd_shown[T % 256]);
        if (T == 39) {
            start = tfpd_shown[T % 256];
        }
        if (T >= 40 && shown < 0 && fpred_distance(tfpd_shown[T % 256].t, start.t) > 0.01) {
            shown = (int)T;
        }
        if (T >= 46) {
            tfpd_measure(T, TFPD_DELAY + 1, &walk);
        }
        assert(T < 40 || fpred_slots[slot].ready_p);
    }
    printf("foot predict, the first walk, slot %u at %.0f steps a second: the key of step 40 shown at step %d; n=%.0f mean %.1f mm (max %.1f at %llu), without %.0f mm; walls %llu%c",
           slot, hz, shown, walk.n, 1000 * walk.sum_m / walk.n, 1000 * walk.max_m,
           (unsigned long long)walk.max_m_at, 1000 * walk.late_m / walk.n,
           (unsigned long long)fpred_walls_met, 10);
    tfpd_hz = 30.0;
    assert(shown == 40 && walk.n > 150 && walk.sum_m / walk.n < 0.05 && !fpred_walls_met &&
           !fpred_guards[1] && !fpred_guards[2]);
}
/* Walking along a wall (forward and into it sideways): after the step that met it the shown camera is at it, not behind it, and
 * the way along it is predicted; walking off again is not held. */
static void tfpd_along_wall(void) {
    tfpd_reset(2, 1, FPRED_PRESENT);
    tfpd_wall_x = tfpd_w.p[0] + 1.0;
    double behind = 0, first = 0, along = 0, off = 0;
    for (uint64_t T = 1; T <= 220; T++) {
        pstk_staged *e = &pstk_ring[1][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        tfpd_pub[T % 256] = cam;
        memset(&r, 0, sizeof(r));
        r.capture16 = (uint16_t)T;
        static const struct {
            unsigned at, id, on;
        } plan[] = {{30, 0x1a, 1},  {32, 0x21, 1},  {130, 0x21, 0},
                    {140, 0x20, 1}, {170, 0x20, 0}, {175, 0x1a, 0}};
        for (unsigned i = 0; i < sizeof(plan) / sizeof(*plan); i++) {
            if (plan[i].at == T) {
                pstk_event *v = &r.events[r.count++];
                v->kind = PSTK_STATE;
                v->id = (uint16_t)plan[i].id;
                v->value = plan[i].on;
            }
        }
        unsigned char bytes[PSTK_BYTES_MAX];
        const unsigned n = pstk_encode(&r, bytes);
        pstk_local *l = &pstk_locals[T % PSTK_RING];
        memset(l, 0, sizeof(*l));
        l->capture = T;
        l->apply = T + TFPD_DELAY;
        l->length = n;
        l->used = 1;
        memcpy(l->bytes, bytes, n);
        e = &pstk_ring[1][(T + TFPD_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = T + TFPD_DELAY;
        e->length = n;
        memcpy(e->bytes, bytes, n);
        e->present = 1;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = 0;
        fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
        fpred_frame(0, 0);
        rdisp_xf x;
        tfpd_eval(0, &x);
        tfpd_shown[T % 256] = x;
        const double over = x.t[0] - tfpd_wall_x;
        if (over > first) {
            first = over;
        }
        if (T >= 80 && T < 130 && over > behind) {
            behind = over;
        }
        if (T >= 86 && T < 130) {
            const double d = fabs(tfpd_shown[(T - TFPD_DELAY - 1) % 256].t[2] - cam.t[2]);
            if (d > along) {
                along = d;
            }
        }
        if (T >= 180) {
            const double d = fpred_distance(tfpd_shown[(T - TFPD_DELAY - 1) % 256].t, cam.t);
            if (d > off) {
                off = d;
            }
        }
    }
    tfpd_wall_x = 1e9;
    printf("foot predict along a wall: met %llu, at most %.0f mm behind it at the first meeting, %.0f mm after; along it off by %.0f mm at most, walked off %.0f mm%c",
           (unsigned long long)fpred_walls_met, 1000 * first, 1000 * behind, 1000 * along, 1000 * off, 10);
    assert(fpred_walls_met >= 1 && first < 0.8 && behind < 0.1 && along < 0.15 && off < 0.1);
}
/* In a cockpit (small): straight into a wall, held, and off it again: the way off is drawn in its key's own step. */
static void tfpd_off_wall(void) {
    tfpd_reset(2, 1, FPRED_PRESENT);
    tfpd_wall_x = tfpd_w.p[0] + 0.6;
    double at = 0, behind = 0;
    int off = -1;
    for (uint64_t T = 1; T <= 160; T++) {
        pstk_staged *e = &pstk_ring[1][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        memset(&r, 0, sizeof(r));
        r.capture16 = (uint16_t)T;
        static const struct {
            unsigned at, id, on;
        } plan[] = {{40, 0x21, 1}, {90, 0x21, 0}, {90, 0x20, 1}, {100, 0x20, 0}};
        for (unsigned i = 0; i < sizeof(plan) / sizeof(*plan); i++) {
            if (plan[i].at == T) {
                pstk_event *v = &r.events[r.count++];
                v->kind = PSTK_STATE;
                v->id = (uint16_t)plan[i].id;
                v->value = plan[i].on;
            }
        }
        unsigned char bytes[PSTK_BYTES_MAX];
        const unsigned n = pstk_encode(&r, bytes);
        pstk_local *l = &pstk_locals[T % PSTK_RING];
        memset(l, 0, sizeof(*l));
        l->capture = T;
        l->apply = T + TFPD_DELAY;
        l->length = n;
        l->used = 1;
        memcpy(l->bytes, bytes, n);
        e = &pstk_ring[1][(T + TFPD_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = T + TFPD_DELAY;
        e->length = n;
        memcpy(e->bytes, bytes, n);
        e->present = 1;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = 0;
        fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
        fpred_frame(0, 0);
        rdisp_xf x;
        tfpd_eval(0, &x);
        if (T >= 80 && T < 90 && x.t[0] - tfpd_wall_x > behind) {
            behind = x.t[0] - tfpd_wall_x;
        }
        if (T == 89) {
            at = x.t[0];
        }
        if (T >= 90 && off < 0 && x.t[0] < at - 0.01) {
            off = (int)T;
        }
    }
    tfpd_wall_x = 1e9;
    printf("foot predict into a wall and off it: %.0f mm behind it while held, the key off it at step 90 shown at step %d; stuck %llu pushed %llu%c",
           1000 * behind, off, (unsigned long long)fpred_guards[1], (unsigned long long)fpred_guards[2], 10);
    assert(behind < 0.05 && off >= 90 && off <= 92 && fpred_guards[1] >= 1 && !fpred_guards[2]);
}
static void tfpd_observe(void) {
    tfpd_reset(3, 1, FPRED_OBSERVE);
    for (uint64_t T = 1; T <= 800; T++) {
        tfpd_tick(T, 1);
        assert(!fpred_leads());
        rdisp_xf x;
        assert(!fpred_pose(&x));
    }
    assert(fpred_frames >= 1500 && !fpred_drawn && fpred_checked > 700 && fpred_slots[3].ready_a &&
           fpred_slots[3].lead > 0);
}
static void tfpd_arming(void) {
    fpred_armed = 0;
    fpred_mode = FPRED_OFF;
    assert(fpred_mode_of("present", 7) == FPRED_PRESENT && fpred_mode_of("observe", 7) == FPRED_OBSERVE &&
           fpred_mode_of("true", 4) == FPRED_OFF && !fpred_mode_of(NULL, 0));
    assert(!fpred_arm(FPRED_OFF, 0) && !fpred_rows_arm(0));
    rdisp_camera_mode = RDISP_OFF;
    assert(!fpred_arm(FPRED_PRESENT, 0) && !strcmp(fpred_stage, "refused"));
    rdisp_camera_mode = RDISP_EXTRAPOLATE;
    assert(fpred_arm(FPRED_PRESENT, 0) && fpred_arm(FPRED_PRESENT, 1) && !fpred_arm(FPRED_OBSERVE, 1));
    assert(fpred_rows_arm(0) && fpred_rows_arm(1));
    fpred_restore();
    assert(!strcmp(fpred_stage, "stopped") && !fpred_leads());
}
/* End to end through stage 2: the walker's camera as the view bank of a walking player (root, player, room, zone, sector). */
static void tfpd_bank(const rdisp_xf *cam) {
    rdisp_xf m[5];
    float f[16];
    unsigned char *table = test_rd_camera + RDISP_TABLE + TRD_BANK * RDISP_TABLE_STRIDE;
    rdisp_identity(&m[1]);
    m[2] = *cam;
    rdisp_compose(&m[2], &test_rft_room_xf, &m[3]);
    rdisp_compose(&m[3], &test_rd_z, &m[4]);
    rdisp_compose(&m[4], &test_rd_q, &m[0]);
    unsigned char *keys[5] = {NULL, test_rft_player, test_rft_room, test_rd_objects[TRD_ZONE],
                              test_rd_objects[TRD_SECTOR]};
    *(unsigned char **)table = test_rft_player;
    *(uint64_t *)(table + RDISP_TABLE_COUNT) = 5;
    for (unsigned i = 0; i < 5; i++) {
        memcpy(table + RDISP_TABLE_ENTRIES + i * RDISP_ENTRY, &keys[i], 8);
        test_rd_floats(&m[i], f);
        memcpy(test_rd_entry(i), f, 64);
    }
    test_rd_floats(cam, f);
    memcpy(test_rft_player_block, f, 64); /* the player's own pose: the camera hangs on it */
}
/* The frame just drawn: entry 2 at the module's pose for it (stage 2's offsets of this frame), the room up composed on it,
 * entry 1 as it was. */
static void tfpd_drawn(const unsigned char before1[64]) {
    rdisp_xf shown, m1, m3, m4, m0;
    fpred_eval(&fpred_slots[1], rdisp_s_camera, rdisp_s_time, &shown);
    assert(fpred_frame_valid && !memcmp(&shown, &fpred_frame_pose, sizeof(shown)));
    rdisp_compose(&shown, &test_rft_room_xf, &m3);
    rdisp_compose(&m3, &test_rd_z, &m4);
    rdisp_compose(&m4, &test_rd_q, &m0);
    assert(test_rd_near(test_rft_seen_entries[2], &shown, 1e-5) &&
           test_rd_near(test_rft_seen_entries[3], &m3, 1e-5));
    assert(test_rd_near(test_rft_seen_entries[4], &m4, 1e-5) &&
           test_rd_near(test_rft_seen_entries[0], &m0, 1e-5));
    float f1[16];
    memcpy(f1, before1, 64);
    rdisp_xf_from(f1, &m1);
    assert(test_rd_near(test_rft_seen_entries[1], &m1, 1e-7));
}
/* A guest camera scope must not consume another slice. */
static void tfpd_spread_draw(void *self) {
    if (tfpd_slot == 1) {
        test_rft_original(self);
        return;
    }
    static pslot_slot walker;
    walker.walking = 1;
    unsigned char *saved;
    memcpy(&saved, test_rd_camera + PWCAM_CHAIN, sizeof(saved));
    const unsigned pictures = fpred_slots[tfpd_slot].spread.pictures;
    pwcam_enter(test_rd_camera, &walker);
    unsigned char *head;
    memcpy(&head, test_rd_camera + PWCAM_CHAIN, sizeof(head));
    assert(pwcam_open && !head);
    test_rft_original(self);
    pwcam_leave();
    memcpy(&head, test_rd_camera + PWCAM_CHAIN, sizeof(head));
    assert(!pwcam_open && head == saved && fpred_slots[tfpd_slot].spread.pictures == pictures);
}
static void tfpd_spread_frame(unsigned t, unsigned slot, const rdisp_xf *cam) {
    const fpred_slot *p = &fpred_slots[slot];
    pstk_record r = {0};
    r.capture16 = (uint16_t)t;
    if (t == 12 || t == 13 || t == 15) {
        const float look[2] = {t == 13 ? -9.0f : 12.0f, t == 15 ? -400.0f : -6.0f};
        for (unsigned a = 0; a < 2; ++a) {
            pstk_event *event = &r.events[r.count++];
            event->kind = PSTK_RANGE;
            event->id = (uint16_t)(7 + a);
            memcpy(&event->value, &look[a], 4);
        }
    }
    tfpd_stage(t, &r);
    stats.issued = t;
    tfpd_bank(cam);
    const pstk_local *record = &pstk_locals[t % PSTK_RING];
    unsigned char wire[PSTK_BYTES_MAX], before[5][64];
    const unsigned length = pstk_encode(&r, wire);
    for (unsigned i = 0; i < 5; ++i) {
        memcpy(before[i], test_rd_entry(i), 64);
    }
    rdisp_camera_mode = t == 14 ? RDISP_INTERPOLATE : RDISP_EXTRAPOLATE;
    fpred_raw_yes[0] = 100;
    const unsigned pictures = t == 12 ? 2 : t == 13 ? 4 : t == 15 ? 1 : 3;
    for (unsigned k = 0; k < pictures; ++k) {
        if (k) {
            test_rd_timing(k / 3.0);
        }
        volatile uint64_t word = 1;
        InterlockedExchange(&rf_frame_open, k != 0);
        render_rng_execute(tfpd_spread_draw, NULL, &word, NULL);
        InterlockedExchange(&rf_frame_open, 0);
        for (unsigned i = 0; i < 5; ++i) {
            assert(!memcmp(test_rd_entry(i), before[i], 64));
        }
        assert(record->length == length && !memcmp(record->bytes, wire, length));
        if (t < 12) {
            continue;
        }
        assert(p->spread.expected == 3 && p->spread.pictures == k + 1 && !p->live && !fpred_live_now);
        const double f = k < 3 ? (k + 1) / 3.0 : 1.0;
        const double yaw = t == 12   ? 0.048 * f
                           : t == 13 ? 0.032 - 0.020 * f
                           : t == 14 ? 0.012
                                     : 0.012 + 0.048 * f;
        const double pitch = t == 12   ? 0.024 * f
                             : t == 13 ? 0.016 + 0.032 * f
                             : t == 14 ? 0.048
                                       : 0.048 + (FPRED_PITCH_FLOOR - 0.048) * f;
        rdisp_xf seen;
        rdisp_xf_from(test_rft_seen_entries[2], &seen);
        assert(fabs(tfpd_yaw_of(&seen) - yaw) < 1e-6 && fabs(asin(seen.r[7]) - pitch) < 1e-6);
        assert(fpred_distance(seen.t, cam->t) < 1e-5);
    }
}
static void tfpd_spread(unsigned slot) {
    tfpd_reset(slot, 1, FPRED_PRESENT);
    assert(pflook_arm(5, 0));
    pfoot_state = PFOOT_WALKING;
    const int on = pwcam_on, published = peye_published;
    unsigned char *walk = peye_walk_fpc, *vt = pwcam_vtables[0], *head;
    const pwcam_detach_fn detach = pwcam_detach;
    memcpy(&head, test_rd_camera + PWCAM_CHAIN, sizeof(head));
    static unsigned char link[256];
    if (slot > 1) {
        pfslots[slot].walking = 1;
        pfslots[slot].fpc = test_rft_fpc[slot];
        peye_walk_fpc = pfslots[slot].fpc;
        peye_published = 1;
        pwcam_on = 1;
        pwcam_detach = NULL;
        pwcam_vtables[0] = link;
        memcpy(link, &pwcam_vtables[0], 8);
        memcpy(test_rd_camera + PWCAM_CHAIN, &pwcam_vtables[0], 8);
    }
    fpred_raw_test = tfpd_raw_read;
    tfpd_raw_now[0] = 40;
    tfpd_raw_now[1] = 0;
    const fpred_slot *p = &fpred_slots[slot];
    rdisp_xf cam;
    tfpd_camera(&tfpd_w, &cam);
    for (unsigned t = 1; t <= 15; ++t) {
        tfpd_spread_frame(t, slot, &cam);
    }
    assert(pflook.pictures == 6 && pflook.carried == 1 && pflook.early && pflook.late && p->spread.left[0]);
    pfoot_state = PFOOT_SEATED;
    if (slot > 1) {
        pfslots[slot].walking = 0;
    }
    stats.issued = 16;
    tfpd_bank(&cam);
    test_rft_slot10(0);
    assert(!fpred_frame_valid && !p->spread.expected && !p->spread.left[0] && !p->spread.left[1]);
    fpred_raw_test = NULL;
    assert(pflook_arm(0, 0));
    memcpy(test_rd_camera + PWCAM_CHAIN, &head, sizeof(head));
    pwcam_vtables[0] = vt;
    pwcam_detach = detach;
    pwcam_on = on;
    peye_published = published;
    peye_walk_fpc = walk;
}
static void tfpd_through_stage2(void) {
    unsigned saved_fps = rf_fps;
    int saved_mode = render_rng_mode, saved_foot = pfoot_armed, saved_pfslot = pfslot_armed;
    unsigned saved_state = pfoot_state;
    unsigned char *saved_registry = *(unsigned char **)(X4P(RSHOT_REGISTRY)), *saved_p1 = pslot_p1;
    unsigned saved_count = pilot_slot_count;
    pilot_slot saved_slots[PILOT_SLOTS];
    memcpy(saved_slots, pilot_slots, sizeof(saved_slots));
    rf_fps = 60;
    stats.active = 1;
    render_rng_mode = RENDER_RNG_SPLIT;
    rf_ready_flag = 1;
    rdisp_is_a_override = test_rd_is_a;
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_MOVE);
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        rfoot_ids[k] = 0; /* no figures: the camera alone */
    }
    test_rd_world(0);
    test_rft_walk_bank = 1;
    pfoot_armed = 1;
    pfoot_state = PFOOT_WALKING;
    tfpd_reset(1, 1, FPRED_PRESENT);
    uint64_t drawn_steps = 0, drawn_renders = 0;
    for (uint64_t T = 1; T <= 700; T++) {
        pstk_staged *e = &pstk_ring[0][T % PSTK_RING];
        pstk_record r;
        if (e->present && e->tick == T) {
            assert(pstk_decode(e->bytes, e->length, &r));
            tfpd_apply(&tfpd_w, &r, T);
            e->present = 0;
        } else {
            memset(&r, 0, sizeof(r));
            tfpd_apply(&tfpd_w, &r, T);
        }
        rdisp_xf cam;
        tfpd_camera(&tfpd_w, &cam);
        tfpd_update(&tfpd_w);
        tfpd_capture(T);
        stats.issued = T;
        tfpd_bank(&cam);
        unsigned char before[5][64];
        for (unsigned i = 0; i < 5; i++) {
            memcpy(before[i], test_rd_entry(i), 64);
        }
        test_rft_slot10(0); /* the step frame */
        for (unsigned i = 0; i < 5; i++) {
            assert(!memcmp(test_rd_entry(i), before[i], 64)); /* put back */
        }
        const fpred_slot *p = &fpred_slots[1];
        if (T >=
            600) { /* the model leads: the step frame draws the room up at the predicted camera, entry 1 as it was */
            assert(p->lead == (double)(TFPD_DELAY + 1));
            tfpd_drawn(before[1]);
            assert(memcmp(test_rft_seen_entries[2], before[2], 64));
            ++drawn_steps;
        }
        test_rft_render(0.5); /* a render-only frame half a step on */
        for (unsigned i = 0; i < 5; i++) {
            assert(!memcmp(test_rd_entry(i), before[i], 64));
        }
        if (T >= 600) {
            assert(rdisp_s_camera > 0.4);
            tfpd_drawn(before[1]);
            ++drawn_renders;
        }
    }
    assert(drawn_steps == 101 && drawn_renders == 101 && fpred_drawn >= 202 && rdisp_check() &&
           rfoot_check());
    /* Not walking: neither the prediction nor the walk drawn; the bank as refilled. */
    pfoot_state = PFOOT_SEATED;
    stats.issued = 701;
    tfpd_bank(&tfpd_pub[0]);
    test_rft_slot10(0);
    assert(!fpred_frame_valid && fpred_resets[FPRED_RESET_WALK] == 1 &&
           !memcmp(test_rft_seen_entries[2], test_rd_entry(2), 64));
    tfpd_spread(1);
    tfpd_spread(2);
    tfpd_spread(8);
    test_rft_walk_bank = 0;
    pfoot_armed = saved_foot;
    pfoot_state = saved_state;
    memset(pfslots, 0, sizeof(pfslots));
    pfslot_armed = saved_pfslot;
    memcpy(pilot_slots, saved_slots, sizeof(saved_slots));
    pilot_slot_count = saved_count;
    pslot_p1 = saved_p1;
    rfoot_armed = 0;
    rfoot_active = 0;
    rfoot_mode = RFOOT_OFF;
    rfoot_stage = "off";
    rdisp_walk_on = 0;
    test_rd_reset(RDISP_OFF, RDISP_OFF);
    rdisp_armed = 0;
    rdisp_active = 0;
    rdisp_stage = "off";
    rdisp_is_a_override = NULL;
    rf_ready_flag = 0;
    rf_gap_first = rf_interval = rf_estimate = rf_frame_start = 0;
    rf_fps = saved_fps;
    render_rng_mode = saved_mode;
    stats.active = 0;
    *(unsigned char **)(X4P(RDISP_UNIVERSE)) = NULL;
    *(uint32_t *)(X4P(RDISP_VIEW_INDEX)) = 0;
    *(unsigned char **)(X4P(RSHOT_REGISTRY)) = saved_registry;
    *(unsigned char **)(X4P(RFOOT_ASSETS)) = NULL;
    for (unsigned t = 3; t <= 4; t++) {
        *(uint64_t *)(X4P(RFOOT_ASSET_COUNTS) + 8u * t) = 0;
    }
    render_rng_calls = render_rng_steps = render_rng_unknown = render_rng_ids = 0;
    render_rng_frame = UINT64_MAX;
    rf_slot10_r_us = rf_slot10_step_us = rf_slot10_r_calls = 0;
}
static void test_foot_predict(void) {
    unsigned saved_hz = gate_tick_hz, saved_delay = pilot_delay, saved_capture = pstk_capture_slot;
    int saved_camera = rdisp_camera_mode;
    uint64_t saved_issued = stats.issued;
    int saved_pfoot = pfoot_armed;
    pfoot_armed = 1; /* the walking ids ride the stock record only with the foot module (pstk_verdict) */
    tfpd_arming();
    tfpd_scenario(1);
    tfpd_scenario(2);
    tfpd_scenario(3);
    tfpd_scenario(8);
    tfpd_lag_zero();
    tfpd_pulse_turns();
    tfpd_hand(1);
    tfpd_hand(2);
    tfpd_hand(8);
    tfpd_live(1, 1);
    tfpd_live(2, 1);
    tfpd_live(8, -1);
    tfpd_live(2, 0);
    tfpd_first_walk(1, 20);
    tfpd_first_walk(2, 25);
    tfpd_first_walk(2, 35);
    tfpd_first_walk(8, 60);
    tfpd_along_wall();
    tfpd_off_wall();
    tfpd_observe();
    { /* rows and status */
        tfpd_reset(2, 1, FPRED_PRESENT);
        assert(fpred_rows_arm(0));
        for (uint64_t T = 1; T <= 700; T++) {
            tfpd_tick(T, 1);
        }
        char text[2048];
        uint64_t next = 0;
        assert(fpred_row_seq == 700 && fpred_row_text(699, text, sizeof(text), &next) && next == 700 &&
               strstr(text, "seq=699 tick=700 lag=1 h=5 got=5 lead=5.00 ready=3 "));
        assert(fpred_row_text(0, text, sizeof(text), &next) && next == 1 && strstr(text, "seq=0 tick=1 "));
        assert(!fpred_row_text(700, text, sizeof(text), &next));
        const int n = fpred_status(text, sizeof(text));
        assert(n > 0 && n < 1950 &&
               strstr(text,
                      "mode=present armed=1 stage=armed slot=2 tick=700 lag=1 h=5 lead=5.00 ready=pa ") &&
               strstr(text, " lat_n="));
        assert(!fpred_status(text, 64));
    }
    tfpd_through_stage2();
    fpred_armed = 0;
    fpred_mode = FPRED_OFF;
    fpred_rows_on = 0;
    fpred_stage = "off";
    fpred_frame_valid = 0;
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    gate_tick_hz = saved_hz;
    pilot_delay = saved_delay;
    pstk_capture_slot = saved_capture;
    rdisp_camera_mode = saved_camera;
    stats.issued = saved_issued;
    pfoot_armed = saved_pfoot;
    rdisp_s_camera = rdisp_s_time = 0;
    puts("foot predict: the own walk's camera at T+d+lag drawn at T from the own records (mouse gains, key rates, speeds, run by "
         "double tap / FP_RUN_FORWARD / FP_RUN, slow, crouch, both axes, the response, the floor's ramp, fitted online), the lag "
         "found, a key shown in its own step, no prediction across a room change, a seated spell or a placement, observe draws "
         "nothing, slots 1 2 3 8, rows and status, end to end through stage 2 (step and render-only frames, entry 1 kept, the "
         "bank put back) PASS");
}
