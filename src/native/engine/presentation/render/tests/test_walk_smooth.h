/* Clock, counters, picture queue and on/off/observe fixtures for a walking camera. */
#include "presentation/render/tests/test_walk_smooth_rows.h"
static uint64_t twsm_rs;
static double twsm_rnd(void) {
    twsm_rs = twsm_rs * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)(twsm_rs >> 11) / 9007199254740992.0;
}
/* The cadence model, a picture at a time: its start (ticks), whether it is a step's picture,
 * the scene's s, the present. */
typedef struct {
    double period, jitter, frame, lat_j, t_step, next_frame, last_start, step_est;
    uint64_t n;
} twsm_cadence;
static void twsm_cadence_init(twsm_cadence *c, double period, double jitter, double frame, double lat_j) {
    memset(c, 0, sizeof(*c));
    c->period = period;
    c->jitter = jitter;
    c->frame = frame;
    c->lat_j = lat_j;
    c->t_step = period;
    c->next_frame = frame;
    c->last_start = -1;
}
static int twsm_next(twsm_cadence *c, double *est, double *present, double *s) {
    double start;
    int step = 0;
    if (c->t_step <= c->next_frame) {
        start = c->t_step < c->last_start + 0.6 * c->frame ? c->last_start + 0.6 * c->frame : c->t_step;
        step = 1;
        ++c->n;
        c->t_step += c->period + (twsm_rnd() * 2 - 1) * c->jitter;
        if (c->t_step < start + 0.05) {
            c->t_step = start + 0.05;
        }
        c->next_frame = start + c->frame;
    } else {
        start = c->next_frame;
        c->next_frame += c->frame;
    }
    c->last_start = start;
    *est = start + 0.12;
    *present = *est + (twsm_rnd() * 2 - 1) * c->lat_j;
    if (step) {
        *s = 0;
        c->step_est = *est;
    } else {
        *s = (*est - c->step_est) / c->period;
        if (*s > 1) {
            *s = 1;
        }
        if (*s < 0) {
            *s = 0;
        }
    }
    return step;
}
#define TWSM_U 1000000.0   /* counter units a tick (the clock's own model) */
static void twsm_clock_model(double period, double jitter, double frame, double lat_j, double *scene_rms,
                             double *eye_rms, wsm_clock_state *out) {
    twsm_rs = 12345;
    twsm_cadence c;
    twsm_cadence_init(&c, period, jitter, frame, lat_j);
    wsm_clock_state k;
    memset(&k, 0, sizeof(k));
    wsm_even es, ee;
    memset(&es, 0, sizeof(es));
    memset(&ee, 0, sizeof(ee));
    double last_s = 0, last_e = 0, last_p = 0;
    int have = 0;
    for (unsigned i = 0; i < 40000; i++) {
        double est, present, s;
        twsm_next(&c, &est, &present, &s);
        const double d = (double)c.n + s,
                     e = wsm_clock_next(&k, c.n, d, (int64_t)(est * TWSM_U), (int64_t)(period * TWSM_U));
        assert(e - (double)c.n <= WSM_AHEAD + 1e-9 && e - (double)c.n >= WSM_BEHIND - 1e-9 &&
               fabs(e - d) <= WSM_RESET + 1e-9);
        if (have) {
            wsm_even_add(&es, d - last_s, present - last_p, 0);
            wsm_even_add(&ee, e - last_e, present - last_p, 0);
        }
        last_s = d;
        last_e = e;
        last_p = present;
        have = 1;
    }
    *scene_rms = wsm_even_rms(&es);
    *eye_rms = wsm_even_rms(&ee);
    *out = k;
}
static void twsm_steady_walk(void) {
    /* The walk's evenness, centered: an even walk 0; standing, a start and a stop count nothing; a
     * picture that stands between two that walk is a stall, one that leaps a jump; a break (no
     * interval) starts the chain anew. */
    {
        wsm_steady w;
        memset(&w, 0, sizeof(w));
        for (unsigned i = 0; i < 10; i++) {
            wsm_steady_add(&w, 0.0, 0.5, 0.01); /* standing */
        }
        for (unsigned i = 0; i < 20; i++) {
            wsm_steady_add(&w, 0.05 * (double)(i < 5 ? i : 5), 0.5, 0.01); /* a start (a ramp), then even */
        }
        for (unsigned i = 0; i < 10; i++) {
            wsm_steady_add(&w, 0.0, 0.5, 0.01); /* a stop */
        }
        assert(!w.stalls && !w.jumps && w.n >= 14 && wsm_steady_rms(&w) < 0.35);
        memset(&w, 0, sizeof(w));
        for (unsigned i = 0; i < 10; i++) {
            wsm_steady_add(&w, 0.1, 0.5, 0.01);
        }
        assert(w.n == 8 && wsm_steady_rms(&w) < 1e-12);
        wsm_steady_add(&w, 0.0, 0.5, 0.01);
        wsm_steady_add(&w, 0.1, 0.5, 0.01);
        wsm_steady_add(&w, 0.3, 0.5, 0.01);
        wsm_steady_add(&w, 0.1, 0.5, 0.01);
        wsm_steady_add(&w, 0.1, 0.5, 0.01);
        assert(w.stalls == 1 && w.jumps == 1);
        wsm_steady_add(&w, NAN, 0, 0);
        wsm_steady_add(&w, 0.0, 0.5, 0.01);
        wsm_steady_add(&w, 0.1, 0.5, 0.01);
        assert(w.k == 2 && w.stalls == 1);
    }
}

static void twsm_clock(void) {
    double s, e;
    wsm_clock_state k;
    twsm_clock_model(1.3, 0.4, 0.25, 0.02, &s, &e, &k);
    printf("walk smooth, the clock in the hand test's cadence (120 fps): scene %.3f, eye %.3f; "
           "resets %llu, held ahead %llu, behind %llu%c",
           s, e, (unsigned long long)k.resets, (unsigned long long)k.ahead, (unsigned long long)k.behind, 10);
    assert(e < 0.15 && e < 0.35 * s && k.resets == 1);
    twsm_clock_model(1.3, 0.4, 0.5, 0.02, &s, &e, &k);
    printf("  60 fps: scene %.3f, eye %.3f%c", s, e, 10);
    assert(e < 0.15 && e < 0.35 * s && k.resets == 1);
    twsm_clock_model(1.0, 0.05, 0.25, 0.02, &s, &e, &k);
    printf("  on time at 30 steps: scene %.3f, eye %.3f%c", s, e, 10);
    assert(e < 0.12 && e < 0.6 * s && k.resets == 1 && !k.ahead);
    /* A step 10 ticks late: the eye waits WSM_AHEAD past the newest step; the step after a jump:
     * anew at the scene's. */
    memset(&k, 0, sizeof(k));
    double t = 0;
    uint64_t n = 1;
    for (unsigned i = 0; i < 40; i++) {
        t += 0.25;
        if (i % 4 == 0) {
            ++n;
        }
        wsm_clock_next(&k, n, (double)n + 0.25 * (i % 4), (int64_t)(t * TWSM_U), (int64_t)TWSM_U);
    }
    for (unsigned i = 0; i < 40; i++) {
        t += 0.25;
        e = wsm_clock_next(&k, n, (double)n + 1.0, (int64_t)(t * TWSM_U), (int64_t)TWSM_U);
    }
    assert(k.ahead > 0 && fabs(e - ((double)n + WSM_AHEAD)) < 1e-12 && k.resets == 1);
    e = wsm_clock_next(&k, n + 9, (double)(n + 9), (int64_t)((t + 0.25) * TWSM_U), (int64_t)TWSM_U);
    assert(k.resets == 2 && e == (double)(n + 9));
    e = wsm_clock_next(&k, n + 8, (double)(n + 8), (int64_t)((t + 0.5) * TWSM_U), (int64_t)TWSM_U);
    assert(k.resets == 3 && e == (double)(n + 8));   /* back: anew */
    twsm_steady_walk();
    /* The evenness: an even motion 0, a stall and a jump counted. */
    wsm_even x;
    memset(&x, 0, sizeof(x));
    for (unsigned i = 0; i < 100; i++) {
        wsm_even_add(&x, 0.25, 0.25, 0);
    }
    assert(x.n == 99 && wsm_even_rms(&x) < 1e-12 && !x.stalls && !x.jumps);
    wsm_even_add(&x, 0.0, 0.25, 0);
    wsm_even_add(&x, 0.5, 0.25, 0);
    assert(x.stalls == 1 && x.jumps == 1 && wsm_even_rms(&x) > 0.1);
    wsm_even_add(&x, 1.0, 0.0, 0);
    wsm_even_add(&x, NAN, 0.25, 0);
    assert(x.n == 101); /* no interval, NaN: nothing */
    memset(&x, 0, sizeof(x));
    for (unsigned i = 0; i < 10; i++) {
        wsm_even_add(&x, 0.001, 0.25, 0.01);
    }
    assert(x.n == 0); /* under the floor: standing */
}
static void twsm_step(unsigned slot, uint64_t T) {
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
    tfpd_capture(T);
    fpred_sample(tfpd_anchor, tfpd_rooms[0], &cam, 0, 0);
}

static void twsm_lift(unsigned slot, double *lift_dy) {
    /* A lift: the vertical of the path's last step is drawn at the scene's s whatever the eye's offset. */
    fpred_slot *p = &fpred_slots[slot];
    p->path_v_un = 3.0;
    rdisp_xf a, b;
    fpred_shift = 0;
    fpred_eval(p, 0.4, 0.4, &a);
    fpred_shift = 0.3;
    fpred_eval(p, 0.7, 0.7, &b);
    fpred_shift = 0;
    rdisp_xf a2, b2;
    p->path_v_un = 0;
    fpred_eval(p, 0.4, 0.4, &a2);
    fpred_eval(p, 0.7, 0.7, &b2);
    *lift_dy =
            fabs((b.t[1] - b2.t[1]) - (a.t[1] - a2.t[1])); /* the lift's part, with and without the offset */
}

/* The walker of test_foot_predict.h stepped at the cadence model's times; each picture drawn
 * through the own walk's prediction at the scene's s (on 0) or with the eye clock (on 1). The
 * drawn eye's metres per picture against the even motion while it walks forward (ticks 70 to
 * 135 of tfpd_script: forward from 40 to 140 under a mouse turn). */
static double twsm_walk(int on, unsigned slot, double *lift_dy) {
    tfpd_reset(slot, 1, FPRED_PRESENT);
    if (on) {
        assert(wsm_arm(WSM_ON, 0) && wsm_armed && wsm_mode == WSM_ON && fpred_raw_scale_on);
    }
    twsm_rs = 99;
    twsm_cadence c;
    twsm_cadence_init(&c, 1.3, 0.4, 0.25, 0.02);
    wsm_even ev = {0};
    double last_t[3] = {0, 0, 0}, last_p = 0;
    int have = 0;
    unsigned frames = 0;
    while (c.n < 140) {
        double est, present, s;
        const int step = twsm_next(&c, &est, &present, &s);
        const uint64_t T = c.n;
        stats.issued = T;
        rdisp_s_camera = rdisp_s_time = s;
        fpred_shift = 0;
        if (on) {
            wsm_clock(T, s, (int64_t)(est * TWSM_U), (int64_t)(1.3 * TWSM_U));
            fpred_shift = wsm_shift();
        }
        if (step) { /* tfpd_tick's step, its frames left out */
            twsm_step(slot, T);
        }
        fpred_frame(s + fpred_shift, s + fpred_shift);
        if (on) {
            assert(fabs(fpred_shift) <= WSM_RESET);
        } else {
            assert(fpred_shift == 0);
        }
        if (!fpred_leads()) {
            have = 0;
            continue;
        }
        const rdisp_xf *x = &fpred_frame_pose;
        if (T >= 70 && T <= 135 && have) {
            wsm_even_add(&ev, fpred_distance(x->t, last_t), present - last_p, 0.5 / 30.0);
            ++frames;
        }
        memcpy(last_t, x->t, sizeof(last_t));
        last_p = present;
        have = 1;
    }
    twsm_lift(slot, lift_dy);
    const double rms = wsm_even_rms(&ev);
    printf("walk smooth, the drawn eye walking (slot %u, %s): %u pictures, evenness %.3f, stalls "
           "%llu, jumps %llu%c",
           slot, on ? "eye clock" : "scene clock", frames, rms, (unsigned long long)ev.stalls,
           (unsigned long long)ev.jumps, 10);
    assert(frames > 200);
    if (on) {
        wsm_armed = 0;
        wsm_mode = WSM_OFF;
        wsm_stage = "off";
        fpred_raw_scale_on = 0;
    }
    return rms;
}
static void twsm_scale(void) {
    tfpd_reset(2, 1, FPRED_PRESENT);
    fpred_raw_scale_on = 0;
    for (unsigned i = 0; i < 12; i++) {
        fpred_fit_add(&fpred_raw_fit[0], 10.0 + (double)i, 0.6 * (10.0 + (double)i));
    }
    assert(fpred_raw_k(0) == 0.0 && fpred_raw_scale(0) == 0.0); /* off: the sign rule only */
    fpred_raw_scale_on = 1;
    assert(fabs(fpred_raw_k(0) - 0.6) < 1e-9 && fpred_raw_k(1) == 0.0);
    fpred_raw_yes[0] = 10;
    assert(fpred_raw_k(0) == 1.0);
    fpred_raw_yes[0] = 0; /* the sign rule first */
    memset(&fpred_raw_fit[0], 0, sizeof(fpred_fit));
    for (unsigned i = 0; i < 12; i++) {
        fpred_fit_add(&fpred_raw_fit[0], 10.0, i % 2 ? 9.0 : 0.5); /* no steady scale: refused */
    }
    assert(fpred_raw_k(0) == 0.0);
    memset(&fpred_raw_fit[0], 0, sizeof(fpred_fit));
    for (unsigned i = 0; i < 12; i++) {
        fpred_fit_add(&fpred_raw_fit[0], 10.0, 0.5); /* steady but too small: refused */
    }
    assert(fpred_raw_k(0) == 0.0);
    memset(&fpred_raw_fit[0], 0, sizeof(fpred_fit));
    for (unsigned i = 0; i < 5; i++) {
        fpred_fit_add(&fpred_raw_fit[0], 10.0, 6.0); /* too few */
    }
    assert(fpred_raw_k(0) == 0.0);
    memset(fpred_raw_fit, 0, sizeof(fpred_raw_fit));
    fpred_raw_scale_on = 0;
}
static void twsm_check_rows(void) {
    char text[4096];
    uint64_t next = 0;
    assert(wsm_row_seq == 800 && wsm_row_text(799, text, sizeof(text), &next) && next == 800 &&
           strstr(text, "seq=799 tick=299 interval_ms=") && strstr(text, " pose=1 x=23.9700 ") &&
           strstr(text, " raw=7,0 live=1 kind=0 shift_us=0 at_us="));
    assert(wsm_row_text(0, text, sizeof(text), &next) && next == 1 &&
           strstr(text, "seq=0 tick=100 interval_ms=0.00 "));
    assert(!wsm_row_text(800, text, sizeof(text), &next));
}

static void twsm_observe(int64_t p, int64_t step) {
    /* Observe: computed and scored, never drawn; off and the stop. */
    assert(wsm_arm(WSM_OBSERVE, 0) && !fpred_raw_scale_on);
    stats.issued = 10;
    wsm_clock(10, 0.5, p, step);
    assert(wsm_frame_ok && !wsm_frame_pick && wsm_shift() == 0);
    wsm_restore();
    assert(!strcmp(wsm_stage, "stopped") && wsm_shift() == 0);
    wsm_armed = 0;
    wsm_mode = WSM_OFF;
    wsm_stage = "off";
    wsm_rows_on = 0;
    fpred_last_valid = 0;
    fpred_live_now = 0;
    memset(fpred_raw, 0, sizeof(fpred_raw));
}

/* The pick, the queue's eye and the rows through RENDER_PACE's present: pictures shown a
 * quarter of a step apart. */
static void twsm_present(void) {
    unsigned saved_hz = gate_tick_hz;
    gate_tick_hz = 30;
    const int64_t step = rf_freq() / 30;
    tfpd_reset(1, 1, FPRED_PRESENT);
    test_rd_pace_reset();
    assert(wsm_arm(WSM_ON, 0) && wsm_rows_arm(0) && wsm_rows_arm(1) && wsm_arm(WSM_ON, 1) &&
           !wsm_arm(WSM_OBSERVE, 1));
    /* The scene even, the eye jerky: after WSM_DWELL the scene's clock draws. */
    int64_t p = 1000 * step;
    for (unsigned k = 0; k < 800; k++) {
        stats.issued = 100 + k / 4;
        wsm_clock(stats.issued, 0.25 * (double)(k % 4), p, step);
        if (k % 2) {
            wsm_frame_e += 0.2; /* the eye's drawn time, jerked */
        }
        rpace_drawn(100.0 + 0.25 * (double)k, RPACE_KIND_STEP, 0);
        fpred_last_valid = 1;
        rdisp_identity(&fpred_last_shown);
        fpred_last_shown.t[0] = 0.03 * (double)k;
        fpred_raw[0] = 7;
        fpred_live_now = 1;
        wsm_item_pose();
        rpace_present(0, p);
        p += step / 4;
    }
    assert(!InterlockedCompareExchange(&wsm_pick, 0, 0) && wsm_switches == 1 && wsm_ev_scene.n > 700 &&
           wsm_ev_scene.ms < 1e-9 && wsm_ev_eye.ms > 0.01);
    assert(wsm_ev_walk.n > 700 && wsm_steady_rms(&wsm_ev_walk) < 1e-9 && !wsm_ev_walk.stalls &&
           wsm_per_step[3] >= 190 && !wsm_per_step[0]);
    char text[4096];
    assert(wsm_ring[0].at == 1000 * step && wsm_ring[799].at == p - step / 4);
    twsm_check_rows();
    /* The scene's picks: the eye draws nothing of its own (no offset) */
    stats.issued = 400;
    wsm_clock(400, 0.5, p, step);
    assert(!wsm_frame_pick && wsm_shift() == 0);
    /* The other way: the eye even, the scene jerky: back to the eye, started at the scene's drawn time. */
    for (unsigned k = 0; k < 1600; k++) {
        stats.issued = 500 + k / 4;
        wsm_clock(stats.issued, 0.25 * (double)(k % 4), p, step);
        rpace_drawn((double)stats.issued + (k % 2 ? 0.45 : 0.25 * (double)(k % 4)), RPACE_KIND_STEP, 0);
        rpace_present(0, p);
        p += step / 4;
    }
    assert(InterlockedCompareExchange(&wsm_pick, 0, 0) && wsm_switches == 2 && wsm_c.resets >= 2);
    stats.issued = 1000;
    wsm_clock(1000, 0.5, p, step);
    assert(wsm_frame_pick && wsm_shift() == wsm_frame_e - wsm_frame_d);
    const int n = wsm_status(text, sizeof(text));
    assert(n > 0 && n < 1500 && strstr(text, "mode=on armed=1 stage=armed pick=eye switches=2 ") &&
           strstr(text, " per_step=") && strstr(text, " rows=2400 even=hold/"));
    assert(!wsm_status(text, 64));
    twsm_observe(p, step);
    test_rd_pace_reset();
    gate_tick_hz = saved_hz;
}
/* ---- real rows (walk-smooth-2): reference timing sample ---- The screen: a display
 * refreshing every refresh_ms that shows, at each refresh, the newest picture presented by
 * then (a window or borderless with vsync off: the test clients' set-up). Each refresh's shown
 * drawn time x against the even advance of refresh_ms of real time, in steps: the rms over 16
 * phases of the refresh grid; *never: the pictures no refresh showed. */
static void twsm_screen(const double *t, const double *x, unsigned n, double refresh_ms, double *rms,
                        double *never) {
    const double tick_ms = 1000.0 / 30.0, want = refresh_ms / tick_ms;
    double sum2 = 0, count = 0, unseen = 0;
    for (unsigned ph = 0; ph < 16; ph++) {
        double v = t[0] + ((double)ph + 0.5) / 16.0 * refresh_ms, last = 0;
        unsigned k = 0, shown = 0, last_k = ~0u;
        int have = 0;
        for (;;) {
            v += refresh_ms;
            while (k + 1 < n && t[k + 1] <= v) {
                ++k;
            }
            if (k + 1 >= n) {
                break;
            }
            if (k != last_k) {
                ++shown;
                last_k = k;
            }
            if (have) {
                const double a = x[k] - last;
                sum2 += (a - want) * (a - want);
                count += 1;
            }
            last = x[k];
            have = 1;
        }
        unseen += (double)(n - 1 - shown);
    }
    *rms = count > 0 ? sqrt(sum2 / count) : 0;
    *never = unseen / (16.0 * (double)(n - 1));
}
static void twsm_walk_metric(double tick_ms, double floor) {
    /* The walk metric. walk-smooth-1's (wsm_even, a 32-picture moving mean) counted the rig's
     * stops and starts: the recorded status said 1,226 stalls and 566 jumps in 2,636 pictures (936 of the
     * stalls with the eye standing still). The centered one counts only a picture that stands or
     * leaps between two that walk. */
    wsm_even old;
    wsm_steady now;
    memset(&old, 0, sizeof(old));
    memset(&now, 0, sizeof(now));
    for (unsigned k = 0; k < TWSM_WALK_N; k++) {
        const double a = twsm_walk_metres[k] / 10000.0, i = twsm_walk_interval[k] / 100.0 / tick_ms;
        wsm_even_add(&old, a, i, floor);
        wsm_steady_add(&now, a, i, floor);
    }
    printf("walk smooth, reference walk (%u pictures): the old measure %.0f judged, %llu stalls, "
           "%llu jumps; the centered one %.0f judged, "
           "rms %.3f, %llu stalls, %llu jumps%c",
           TWSM_WALK_N, old.n, (unsigned long long)old.stalls, (unsigned long long)old.jumps, now.n,
           wsm_steady_rms(&now), (unsigned long long)now.stalls, (unsigned long long)now.jumps, 10);
    assert(old.stalls >= 100 && old.jumps >= 60); /* the fault, as it was */
    assert(now.n >= 200 && now.stalls <= 12 && 10 * now.stalls < old.stalls && 4 * now.jumps < old.jumps);
}

static void twsm_due_edges(void) {
    int64_t shift = 0; /* the rule's edges: never earlier, at most the cap */
    assert(wsm_mid_due(100, 0, 50, 0, 30, &shift) == 100 && shift == 0);
    assert(wsm_mid_due(100, 80, 50, 10, 30, &shift) == 120 && shift == 20);
    assert(wsm_mid_due(100, 200, 50, 0, 30, &shift) == 130 && shift == 30);
}

static void twsm_live_rows(void) {
    const double tick_ms = 1000.0 / 30.0, floor = WSM_WALK_MPS / 30.0;
    twsm_walk_metric(tick_ms, floor);
    /* The cadence: the recorded presents of two pictures a step (the step's and the midstep). */
    static double t[TWSM_CAD_N], xd[TWSM_CAD_N], xe[TWSM_CAD_N], xp[TWSM_CAD_N], t2[TWSM_CAD_N],
            x2[TWSM_CAD_N];
    double steps = 0, span = 0;
    for (unsigned k = 0; k < TWSM_CAD_N; k++) {
        t[k] = k ? t[k - 1] + twsm_cad_interval[k] / 100.0 : 0;
        xd[k] = (k ? xd[k - 1] : 0) + twsm_cad_d[k] / 10000.0;
        xe[k] = (k ? xe[k - 1] : 0) + twsm_cad_e[k] / 10000.0;
        xp[k] = t[k] / tick_ms;
        if (k) {
            span += twsm_cad_interval[k] / 100.0;
            steps += twsm_cad_step[k] == '1';
        }
    }
    const double refresh = 1000.0 / 60.0, period = span / steps;
    double scene, eye, perfect, never_s, never_e, never_p;
    twsm_screen(t, xd, TWSM_CAD_N, refresh, &scene, &never_s);
    twsm_screen(t, xe, TWSM_CAD_N, refresh, &eye, &never_e);
    twsm_screen(t, xp, TWSM_CAD_N, refresh, &perfect, &never_p);
    printf("walk smooth, presents on a 60 Hz screen (step period %.1f ms): judder scene "
           "%.3f, eye clock %.3f, a perfect clock %.3f; "
           "%.1f %% of the pictures never shown%c",
           period, scene, eye, perfect, 100.0 * never_p, 10);
    /* walk-smooth-1's model said the eye clock is several times more even than the scene's (its
     * test: under 0.35 to 0.6 x): on the real cadence it is not, and no drawn clock can be: the
     * pictures themselves come unevenly against the refresh. */
    assert(!(eye < 0.6 * scene) && perfect > 0.15 && never_p > 0.03);
    /* Even presenting: the midstep picture (a new step's picture before it) held to half a step
     * period after the step's picture, at most half a refresh (wsm_mid_due; its lag to the present
     * is in the times here, so lag 0). */
    const int64_t U = 1000000;
    double held_max = 0;
    unsigned held = 0;
    for (unsigned k = 0; k < TWSM_CAD_N; k++) {
        t2[k] = t[k];
        if (k && twsm_cad_step[k] == '0' && twsm_cad_step[k - 1] == '1') {
            int64_t shift = 0;
            const int64_t due = wsm_mid_due((int64_t)(t[k] * U), (int64_t)(t2[k - 1] * U),
                                            (int64_t)(period / 2 * U), 0, (int64_t)(refresh / 2 * U), &shift);
            t2[k] = (double)due / (double)U;
            if (shift > 0) {
                ++held;
            }
            if ((double)shift / (double)U > held_max) {
                held_max = (double)shift / (double)U;
            }
            assert(shift >= 0 && (double)shift / (double)U <= refresh / 2 + 1e-6);
        }
        x2[k] = t2[k] / tick_ms;
    }
    double even, never_even;
    twsm_screen(t2, x2, TWSM_CAD_N, refresh, &even, &never_even);
    printf("  held evenly: judder %.3f (was %.3f), never shown %.1f %% (was %.1f %%); %u "
           "pictures held, at most %.1f ms%c",
           even, perfect, 100.0 * never_even, 100.0 * never_p, held, held_max, 10);
    assert(even < 0.8 * perfect && never_even < 0.6 * never_p && held > 100);
}
static void twsm_arming(void) {
    assert(wsm_mode_of("on", 2) == WSM_ON && wsm_mode_of("observe", 7) == WSM_OBSERVE &&
           wsm_mode_of("true", 4) == WSM_OFF && !wsm_mode_of(NULL, 0));
    fpred_armed = 0;
    assert(!wsm_arm(WSM_ON, 0) && !strcmp(wsm_stage, "refused") && !wsm_armed && !wsm_rows_arm(0));
    assert(!wsm_arm(WSM_OFF, 0));
    wsm_stage = "off";
}
static void test_walk_smooth(void) {
    unsigned saved_hz = gate_tick_hz, saved_delay = pilot_delay, saved_capture = pstk_capture_slot;
    int saved_camera = rdisp_camera_mode;
    uint64_t saved_issued = stats.issued;
    int saved_pfoot = pfoot_armed;
    pfoot_armed = 1;
    twsm_arming();
    twsm_clock();
    twsm_scale();
    twsm_live_rows();
    twsm_due_edges();
    double lift_off = 0, lift_on = 0;
    const double off = twsm_walk(0, 2, &lift_off), on = twsm_walk(1, 2, &lift_on),
                 on8 = twsm_walk(1, 8, &lift_on);
    assert(on < 0.6 * off && on8 < 0.6 * off && lift_on < 1e-9 && lift_off < 1e-9);
    twsm_present();
    fpred_armed = 0;
    fpred_mode = FPRED_OFF;
    fpred_rows_on = 0;
    fpred_stage = "off";
    fpred_frame_valid = 0;
    fpred_shift = 0;
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    gate_tick_hz = saved_hz;
    pilot_delay = saved_delay;
    pstk_capture_slot = saved_capture;
    rdisp_camera_mode = saved_camera;
    stats.issued = saved_issued;
    pfoot_armed = saved_pfoot;
    rdisp_s_camera = rdisp_s_time = 0;
    puts("walk smooth: recorded timing: the old walk measure's stop-and-go faults gone, the eye "
         "clock alone no help on the real "
         "cadence, the midstep held evenly at most half a refresh: fewer pictures never shown, "
         "less judder PASS");
    puts("walk smooth: the eye clock several times more even than the scene's in the hand test's "
         "cadence, bounded, held at a late "
         "step, anew after a jump; the own walking eye drawn evenly per picture through the "
         "prediction (slots 2 and 8) where the "
         "scene's clock jerks it, a lift on the scene's clock; the mouse counters' scale; the "
         "pick by score both ways; the queue's "
         "eye, rows, status, arming, observe and the stop PASS");
}
