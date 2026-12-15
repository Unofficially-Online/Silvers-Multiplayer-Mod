/* Choose the scene clock or the walking clock from the last window of displayed pictures.
 * The eye shift never changes the simulation, a record or the vertical motion of a lift. */
#define WSM_MARGIN 0.8
#define WSM_DWELL 600u
#define WSM_GAP_MS 250u
#define WSM_ROWS 2048u
#define WSM_WALK_MPS 0.5      /* the eye's mean speed over this: it walks (its evenness counts) */
#define WSM_TURN_RPS 0.3      /* the view's mean turn over this: it turns */
#define WSM_PLACE_M 1.0       /* more than this between two pictures: a placement, not a walk (no sample) */
enum {
    WSM_OFF,
    WSM_ON,
    WSM_OBSERVE
};
typedef struct {
    uint64_t seq, tick;
    int pick, pose, live, raw[2], kind, shift_us;
    double interval_ms, d_scene, d_eye, t[3], yaw, pitch;
    uint64_t sim_tick;
    int64_t at;
    double look[2], sim_yaw, sim_pitch;
} wsm_row;
typedef struct {
    int mode, rows_on;
    const char *stage;

    wsm_clock_state c;
    int frame_ok, frame_pick;
    double frame_d, frame_e, frame_shift;
    uint64_t frame_seq;
    uint64_t frames[2], corr_seen;
    double corr_m[2], corr_rad[2];

    volatile LONG pick, rebase;
    wsm_even ev_scene, ev_eye;
    wsm_steady ev_walk, ev_walk_w, ev_turn;
    int m_have, m_pose;
    int64_t m_p;
    double m_d, m_e, m_t[3], m_yaw;
    uint64_t m_tick, m_count;
    uint64_t per_step[5], since, switches;
    wsm_row ring[WSM_ROWS];
    uint64_t row_seq;

    uint64_t even_plans, even_held, even_capped, even_sum_us, even_max_us;
    volatile LONG64 even_step_lag, even_mid_lag, even_step_present;
    volatile LONG even_shift_us;
} wsm_state;
static wsm_state wsm = {.stage = "off", .pick = 1};
#define wsm_c wsm.c
#define wsm_corr_m wsm.corr_m
#define wsm_corr_rad wsm.corr_rad
#define wsm_corr_seen wsm.corr_seen
#define wsm_ev_eye wsm.ev_eye
#define wsm_ev_scene wsm.ev_scene
#define wsm_ev_turn wsm.ev_turn
#define wsm_ev_walk wsm.ev_walk
#define wsm_ev_walk_w wsm.ev_walk_w
#define wsm_even_capped wsm.even_capped
#define wsm_even_held wsm.even_held
#define wsm_even_max_us wsm.even_max_us
#define wsm_even_mid_lag wsm.even_mid_lag
#define wsm_even_plans wsm.even_plans
#define wsm_even_shift_us wsm.even_shift_us
#define wsm_even_step_lag wsm.even_step_lag
#define wsm_even_step_present wsm.even_step_present
#define wsm_even_sum_us wsm.even_sum_us
#define wsm_frame_d wsm.frame_d
#define wsm_frame_e wsm.frame_e
#define wsm_frame_ok wsm.frame_ok
#define wsm_frame_pick wsm.frame_pick
#define wsm_frame_seq wsm.frame_seq
#define wsm_frame_shift wsm.frame_shift
#define wsm_frames wsm.frames
#define wsm_m_count wsm.m_count
#define wsm_m_d wsm.m_d
#define wsm_m_e wsm.m_e
#define wsm_m_have wsm.m_have
#define wsm_m_p wsm.m_p
#define wsm_m_pose wsm.m_pose
#define wsm_m_t wsm.m_t
#define wsm_m_tick wsm.m_tick
#define wsm_m_yaw wsm.m_yaw
#define wsm_mode wsm.mode
#define wsm_per_step wsm.per_step
#define wsm_pick wsm.pick
#define wsm_rebase wsm.rebase
#define wsm_ring wsm.ring
#define wsm_row_seq wsm.row_seq
#define wsm_rows_on wsm.rows_on
#define wsm_since wsm.since
#define wsm_stage wsm.stage
#define wsm_switches wsm.switches

/* Frame timing crosses the presentation and scheduling threads. Both midstep implementations
 * use these accesses to the walking clock's shared counters. */
static int64_t wsm_lag(int is_step) {
    return InterlockedCompareExchange64(is_step ? &wsm_even_step_lag : &wsm_even_mid_lag, 0, 0);
}
static void wsm_store_lag(int is_step, int64_t lag) {
    InterlockedExchange64(is_step ? &wsm_even_step_lag : &wsm_even_mid_lag, lag);
}
static int64_t wsm_seen(void) {
    return InterlockedCompareExchange64(&wsm_even_step_present, 0, 0);
}
static void wsm_mark_step(int64_t now) {
    InterlockedExchange64(&wsm_even_step_present, now);
}
static void wsm_clear_shift(void) {
    InterlockedExchange(&wsm_even_shift_us, 0);
}
static int wsm_plan(int64_t shift, int capped) {
    ++wsm_even_plans;
    if (shift <= 0) {
        return 0;
    }
    if (capped) {
        ++wsm_even_capped;
        return 0;
    }
    const uint64_t us = rf_us(shift);
    ++wsm_even_held;
    wsm_even_sum_us += us;
    if (us > wsm_even_max_us) {
        wsm_even_max_us = us;
    }
    InterlockedExchange(&wsm_even_shift_us, (LONG)us);
    return wsm_mode == WSM_ON;
}

static void wsm_clock(uint64_t n, double s, int64_t at, int64_t unit) {
    wsm_frame_ok = 0;
    wsm_frame_pick = 0;
    wsm_frame_shift = 0;
    if (!wsm_armed || wsm_mode == WSM_OFF) {
        return;
    }
    const double d = (double)n + s;
    if (InterlockedExchange(&wsm_rebase, 0)) {
        wsm_c.valid = 0;   /* a switch to the eye: it starts at the scene's drawn time */
    }
    const double e = wsm_clock_next(&wsm_c, n, d, at, unit);
    wsm_frame_d = d;
    wsm_frame_e = e;
    wsm_frame_ok = 1;
    ++wsm_frame_seq;
    wsm_frame_pick = wsm_mode == WSM_ON && InterlockedCompareExchange(&wsm_pick, 0, 0) != 0;
    if (wsm_frame_pick) {
        wsm_frame_shift = e - d;
    }
    ++wsm_frames[wsm_frame_pick];
}
static double wsm_shift(void) {
    return wsm_frame_shift;
}
/* Slot 10, under rpace_lock (rpace_drawn_alt): the picture's clock. */
static void wsm_item_open(wsm_item *eye, int kind) {
    memset(eye, 0, sizeof(*eye));
    if (!wsm_armed || !wsm_frame_ok) {
        return;
    }
    eye->has = 1;
    eye->seq = wsm_frame_seq;
    eye->d = wsm_frame_e;
    eye->pick = wsm_frame_pick;
    eye->kind = kind;
    eye->shift_us = kind == RPACE_KIND_MID ? (int)InterlockedCompareExchange(&wsm_even_shift_us, 0, 0) : 0;
}
/* Slot 10, after the own walk's frame (rdisp_enter): the eye it shows, onto the picture's
 * queue item; the step's correction. */
static void wsm_item_pose(void) {
    if (!wsm_armed || !wsm_frame_ok) {
        return;
    }
    if (fpred_step_n != wsm_corr_seen) {
        wsm_corr_seen = fpred_step_n;
        for (unsigned k = 0; k < 2; k++) {
            if (fpred_step_cp_m > wsm_corr_m[k]) {
                wsm_corr_m[k] = fpred_step_cp_m;
            }
            if (fpred_step_cr_rad > wsm_corr_rad[k]) {
                wsm_corr_rad[k] = fpred_step_cr_rad;
            }
        }
    }
    if (!fpred_last_valid) {
        return;
    }
    const rdisp_xf *x = &fpred_last_shown;
    const double up = x->r[7] > 1.0 ? 1.0 : x->r[7] < -1.0 ? -1.0 : x->r[7];
    AcquireSRWLockExclusive(&rpace_lock);
    if (rpace_count) {
        rpace_item *it = &rpace_queue[(rpace_head + rpace_count - 1) % RPACE_QUEUE];
        if (it->eye.has && it->eye.seq == wsm_frame_seq) {
            it->eye.pose = 1;
            memcpy(it->eye.t, x->t, sizeof(it->eye.t));
            it->eye.yaw = atan2(x->r[6], x->r[8]);
            it->eye.pitch = asin(up);
            it->eye.look[0] = pflook.total[0];
            it->eye.look[1] = pflook.total[1];
            it->eye.sim_yaw = pflook.sim_yaw;
            it->eye.sim_pitch = pflook.sim_pitch;
            it->eye.sim_tick = pflook.sim_tick;
            it->eye.live = fpred_live_now;
            it->eye.raw[0] = fpred_raw[0];
            it->eye.raw[1] = fpred_raw[1];
        }
    }
    ReleaseSRWLockExclusive(&rpace_lock);
}
static void wsm_record(const wsm_item *eye, double d, uint64_t tick, int64_t now, double interval_ms) {
    if (!wsm_m_have || tick != wsm_m_tick) { /* shown pictures per step */
        if (wsm_m_have && wsm_m_count) {
            ++wsm_per_step[wsm_m_count > 5 ? 4 : wsm_m_count - 1];
        }
        wsm_m_tick = tick;
        wsm_m_count = 0;
    }
    ++wsm_m_count;
    if (wsm_rows_on) {
        wsm_row *r = &wsm_ring[wsm_row_seq % WSM_ROWS];
        memset(r, 0, sizeof(*r));
        r->seq = wsm_row_seq;
        r->tick = tick;
        r->pick = eye->pick;
        r->kind = eye->kind;
        r->shift_us = eye->shift_us;
        r->at = now;
        r->look[0] = eye->look[0];
        r->look[1] = eye->look[1];
        r->sim_yaw = eye->sim_yaw;
        r->sim_pitch = eye->sim_pitch;
        r->sim_tick = eye->sim_tick;
        r->pose = eye->pose;
        r->live = eye->live;
        r->raw[0] = eye->raw[0];
        r->raw[1] = eye->raw[1];
        r->interval_ms = interval_ms;
        r->d_scene = d;
        r->d_eye = eye->d;
        memcpy(r->t, eye->t, sizeof(r->t));
        r->yaw = eye->yaw;
        r->pitch = eye->pitch;
        ++wsm_row_seq;
    }
}

/* The main thread, at the present that shows a picture (rpace_present, under rpace_lock): d
 * the scene's drawn time, tick its step, now the present, step a tick in counter units. */
static void wsm_present(const wsm_item *eye, double d, uint64_t tick, int64_t now, int64_t step) {
    if (!wsm_armed || !eye->has || step <= 0) {
        wsm_m_have = 0;
        return;
    }
    const int64_t f = rf_freq();
    const int ok = wsm_m_have && now > wsm_m_p && (now - wsm_m_p) * 1000 <= (int64_t)WSM_GAP_MS * f;
    const double i = ok ? (double)(now - wsm_m_p) / (double)step : 0.0, tick_s = (double)step / (double)f;
    if (ok) {
        const double as = d - wsm_m_d, ae = eye->d - wsm_m_e;
        if (as >= -0.5 && as <= 4.0 && ae >= -0.5 && ae <= 4.0) {
            wsm_even_add(&wsm_ev_scene, as, i, 0.0);
            wsm_even_add(&wsm_ev_eye, ae, i, 0.0);
            if (wsm_mode == WSM_ON) { /* Switch only after a sustained improvement. */
                const int pick = InterlockedCompareExchange(&wsm_pick, 0, 0) != 0, other = !pick;
                const double ms[2] = {wsm_ev_scene.ms, wsm_ev_eye.ms};
                if (++wsm_since >= WSM_DWELL && ms[other] < WSM_MARGIN * ms[pick]) {
                    if (other) {
                        InterlockedExchange(&wsm_rebase, 1);
                    }
                    InterlockedExchange(&wsm_pick, other);
                    wsm_since = 0;
                    ++wsm_switches;
                }
            }
        }
        if (eye->pose && wsm_m_pose) { /* the drawn eye: its metres and its turn per picture */
            const double dx[3] = {eye->t[0] - wsm_m_t[0], eye->t[1] - wsm_m_t[1], eye->t[2] - wsm_m_t[2]},
                         m = sqrt(dx[0] * dx[0] + dx[1] * dx[1] + dx[2] * dx[2]);
            const double walked = m <= WSM_PLACE_M ? m : NAN; /* a placement breaks the chain */
            wsm_steady_add(&wsm_ev_walk, walked, i, WSM_WALK_MPS * tick_s);
            wsm_steady_add(&wsm_ev_walk_w, walked, i, WSM_WALK_MPS * tick_s);
            double yaw = eye->yaw - wsm_m_yaw;
            while (yaw > 3.14159265358979) {
                yaw -= 6.28318530717959;
            }
            while (yaw < -3.14159265358979) {
                yaw += 6.28318530717959;
            }
            wsm_steady_add(&wsm_ev_turn, fabs(yaw), i, WSM_TURN_RPS * tick_s);
        } else {
            wsm_steady_add(&wsm_ev_walk, NAN, 0, 0);
            wsm_steady_add(&wsm_ev_walk_w, NAN, 0, 0);
            wsm_steady_add(&wsm_ev_turn, NAN, 0, 0);
        }
    } else {
        wsm_steady_add(&wsm_ev_walk, NAN, 0, 0);
        wsm_steady_add(&wsm_ev_walk_w, NAN, 0, 0);
        wsm_steady_add(&wsm_ev_turn, NAN, 0, 0);
    }
    wsm_record(eye, d, tick, now, ok ? (double)(now - wsm_m_p) * 1000.0 / (double)f : 0.0);
    wsm_m_have = 1;
    wsm_m_p = now;
    wsm_m_d = d;
    wsm_m_e = eye->d;
    wsm_m_pose = eye->pose;
    memcpy(wsm_m_t, eye->t, sizeof(wsm_m_t));
    wsm_m_yaw = eye->yaw;
}

/* ---- arming, status, rows ---- */
static int wsm_mode_of(const char *text, size_t length) {
    if (text && length == 2 && !memcmp(text, "on", 2)) {
        return WSM_ON;
    }
    if (text && length == 7 && !memcmp(text, "observe", 7)) {
        return WSM_OBSERVE;
    }
    return WSM_OFF;
}
/* gate.walk_smooth(mode): after gate.foot_predict, before the start; afterwards the same mode
 * only. Reads no engine memory. */
static int wsm_arm(int mode, int started) {
    if (mode != WSM_ON && mode != WSM_OBSERVE) {
        return 0;
    }
    if (started) {
        return wsm_armed && wsm_mode == mode;
    }
    if (!fpred_armed) {
        wsm_stage = "refused";
        return 0;
    }
    AcquireSRWLockExclusive(&rpace_lock);
    memset(&wsm_c, 0, sizeof(wsm_c));
    wsm_frame_ok = wsm_frame_pick = 0;
    wsm_frame_d = wsm_frame_e = wsm_frame_shift = 0;
    wsm_frame_seq = 0;
    memset(wsm_frames, 0, sizeof(wsm_frames));
    wsm_corr_seen = fpred_step_n;
    memset(wsm_corr_m, 0, sizeof(wsm_corr_m));
    memset(wsm_corr_rad, 0, sizeof(wsm_corr_rad));
    InterlockedExchange(&wsm_pick, mode == WSM_ON);
    InterlockedExchange(&wsm_rebase, 0);
    memset(&wsm_ev_scene, 0, sizeof(wsm_even));
    memset(&wsm_ev_eye, 0, sizeof(wsm_even));
    memset(&wsm_ev_walk_w, 0, sizeof(wsm_steady));
    memset(&wsm_ev_turn, 0, sizeof(wsm_steady));
    memset(&wsm_ev_walk, 0, sizeof(wsm_steady));
    wsm_even_plans = wsm_even_held = wsm_even_capped = wsm_even_sum_us = wsm_even_max_us = 0;
    InterlockedExchange64(&wsm_even_step_lag, 0);
    InterlockedExchange64(&wsm_even_mid_lag, 0);
    InterlockedExchange64(&wsm_even_step_present, 0);
    InterlockedExchange(&wsm_even_shift_us, 0);
    wsm_m_have = wsm_m_pose = 0;
    wsm_m_p = 0;
    wsm_m_tick = wsm_m_count = 0;
    memset(wsm_per_step, 0, sizeof(wsm_per_step));
    wsm_since = wsm_switches = 0;
    wsm_row_seq = 0;
    wsm_rows_on = 0;
    wsm_mode = mode;
    wsm_armed = 1;
    wsm_stage = "armed";
    fpred_raw_scale_on = mode == WSM_ON;
    ReleaseSRWLockExclusive(&rpace_lock);
    return 1;
}
/* gate.walk_smooth_rows(): a WALK_SMOOTH_ROW per shown picture, after gate.walk_smooth. */
static int wsm_rows_arm(int started) {
    if (!wsm_armed) {
        return 0;
    }
    if (started) {
        return wsm_rows_on;
    }
    wsm_rows_on = 1;
    return 1;
}
/* The session's stop: the eye drawn at the scene's clock again (stage 2 puts its bank back). */
static void wsm_restore(void) {
    wsm_frame_shift = 0;
    wsm_frame_pick = 0;
    fpred_shift = 0;
    if (wsm_armed) {
        wsm_stage = "stopped";
    }
}
static int wsm_row_text(uint64_t seq, char *out, size_t capacity, uint64_t *next) {
    AcquireSRWLockExclusive(&rpace_lock);
    if (seq >= wsm_row_seq) {
        ReleaseSRWLockExclusive(&rpace_lock);
        return 0;
    }
    if (wsm_row_seq - seq > WSM_ROWS) {
        seq = wsm_row_seq - WSM_ROWS;
    }
    const wsm_row r = wsm_ring[seq % WSM_ROWS];
    ReleaseSRWLockExclusive(&rpace_lock);
    const int n =
            snprintf(out, capacity,
                     "seq=%llu tick=%llu interval_ms=%.2f d=%.4f e=%.4f pick=%d pose=%d x=%.4f y=%.4f "
                     "z=%.4f yaw=%.5f pitch=%.5f "
                     "raw=%d,%d live=%d kind=%d shift_us=%d at_us=%.0f lx=%.4f ly=%.4f "
                     "syaw=%.5f spitch=%.5f stick=%llu",
                     (unsigned long long)r.seq, (unsigned long long)r.tick, r.interval_ms, r.d_scene, r.d_eye,
                     r.pick, r.pose, r.t[0], r.t[1], r.t[2], r.yaw, r.pitch, r.raw[0], r.raw[1], r.live,
                     r.kind, r.shift_us, rf_freq() > 0 ? (double)r.at * 1e6 / (double)rf_freq() : 0.0,
                     r.look[0], r.look[1], r.sim_yaw, r.sim_pitch, (unsigned long long)r.sim_tick);
    *next = seq + 1;
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static int wsm_even_text(const wsm_even *x, char *out, size_t capacity) {
    return snprintf(out, capacity, "%.0f/%.0f/%llu/%llu", x->n, 1000.0 * wsm_even_rms(x),
                    (unsigned long long)x->stalls, (unsigned long long)x->jumps);
}
static int wsm_steady_text(const wsm_steady *x, char *out, size_t capacity) {
    return snprintf(out, capacity, "%.0f/%.0f/%llu/%llu", x->n, 1000.0 * wsm_steady_rms(x),
                    (unsigned long long)x->stalls, (unsigned long long)x->jumps);
}
static int wsm_status(char *out, size_t capacity) {
    char scene[96], eye[96], walk[96], walk_w[96], turn[96];
    AcquireSRWLockExclusive(&rpace_lock);
    wsm_even_text(&wsm_ev_scene, scene, sizeof(scene));
    wsm_even_text(&wsm_ev_eye, eye, sizeof(eye));
    wsm_steady_text(&wsm_ev_walk, walk, sizeof(walk));
    wsm_steady_text(&wsm_ev_walk_w, walk_w, sizeof(walk_w));
    wsm_steady_text(&wsm_ev_turn, turn, sizeof(turn));
    const double score[2] = {1000.0 * sqrt(wsm_ev_scene.ms > 0 ? wsm_ev_scene.ms : 0.0),
                             1000.0 * sqrt(wsm_ev_eye.ms > 0 ? wsm_ev_eye.ms : 0.0)};
    uint64_t per[5];
    memcpy(per, wsm_per_step, sizeof(per));
    const uint64_t switches = wsm_switches, rows = wsm_row_seq;
    {
        const unsigned k = wsm_ev_walk_w.k;
        const double a[2] = {wsm_ev_walk_w.a[0], wsm_ev_walk_w.a[1]},
                     i[2] = {wsm_ev_walk_w.i[0], wsm_ev_walk_w.i[1]};
        memset(&wsm_ev_walk_w, 0, sizeof(wsm_steady));
        wsm_ev_walk_w.k = k;
        memcpy(wsm_ev_walk_w.a, a, sizeof(a));
        memcpy(wsm_ev_walk_w.i, i, sizeof(i));
    } /* the window's counts anew, the chain kept */
    ReleaseSRWLockExclusive(&rpace_lock);
    const fpred_fit *fx = &fpred_raw_fit[0], *fy = &fpred_raw_fit[1];
    const int n = snprintf(
            out, capacity,
            "mode=%s armed=%d stage=%s pick=%s switches=%llu frames=%llu/%llu resets=%llu "
            "holds=%llu/%llu offset_max=%.3f pull_max=%.4f "
            "scene=%s eye=%s score_x1000=%.0f/%.0f walk=%s w_walk=%s turn=%s "
            "per_step=%llu/%llu/%llu/%llu/%llu "
            "corr_mm=%.1f/%.1f corr_mrad=%.2f/%.2f scale=%.3f,%.3f "
            "fit=%.3f/%.2f/%.1f,%.3f/%.2f/%.1f rows=%llu "
            "even=%s/%llu/%llu/%llu/%llu/%llu lag_us=%lld/%lld",
            wsm_mode == WSM_ON        ? "on"
            : wsm_mode == WSM_OBSERVE ? "observe"
                                      : "off",
            wsm_armed, wsm_stage, InterlockedCompareExchange(&wsm_pick, 0, 0) ? "eye" : "scene",
            (unsigned long long)switches, (unsigned long long)wsm_frames[1],
            (unsigned long long)wsm_frames[0], (unsigned long long)wsm_c.resets,
            (unsigned long long)wsm_c.ahead, (unsigned long long)wsm_c.behind, wsm_c.offset_max,
            wsm_c.pull_max, scene, eye, score[0], score[1], walk, walk_w, turn, (unsigned long long)per[0],
            (unsigned long long)per[1], (unsigned long long)per[2], (unsigned long long)per[3],
            (unsigned long long)per[4], 1000.0 * wsm_corr_m[0], 1000.0 * wsm_corr_m[1],
            1000.0 * wsm_corr_rad[0], 1000.0 * wsm_corr_rad[1], fpred_raw_scale(0), fpred_raw_scale(1),
            fpred_fit_gain(fx), fpred_fit_unexplained(fx), fx->n, fpred_fit_gain(fy),
            fpred_fit_unexplained(fy), fy->n, (unsigned long long)rows,
            wsm_mode == WSM_ON ? "hold" : "measure", (unsigned long long)wsm_even_plans,
            (unsigned long long)wsm_even_held, (unsigned long long)wsm_even_capped,
            (unsigned long long)(wsm_even_held ? wsm_even_sum_us / wsm_even_held : 0),
            (unsigned long long)wsm_even_max_us,
            (long long)(InterlockedCompareExchange64(&wsm_even_step_lag, 0, 0) * 1000000 / rf_freq()),
            (long long)(InterlockedCompareExchange64(&wsm_even_mid_lag, 0, 0) * 1000000 / rf_freq()));
    wsm_corr_m[0] = wsm_corr_rad[0] = 0;
    return n > 0 && (size_t)n < capacity ? n : 0;
}
