/* Render display, part: RENDER_PACE, the frames as shown (a measurement on every client with
 * render-only frames), and the display clock's arming (gate.render_clock). */

/* ---- The frames as shown (RENDER_PACE, a measurement on every client with render-only frames) ---- */

/* Each slot 10 call's drawn time waits in a queue for the present that shows it. Per shown frame: the drawn
 * advance against the real interval, both in steps: the judder and the drawn speed. Each kind of frame also
 * keeps how late its real present came against the clock's estimate; the smooth clock adds that. */
static volatile LONG64
        rpace_late[RPACE_KINDS]; /* counter units; written by the main thread, read on the MoveWorker */
static uint64_t rpace_late_n[RPACE_KINDS];
static int64_t rpace_late_of(int kind) {
    return kind >= 0 && kind < RPACE_KINDS ? InterlockedCompareExchange64(&rpace_late[kind], 0, 0) : 0;
}
static rpace_item rpace_queue[RPACE_QUEUE];
static unsigned rpace_head, rpace_count;
static SRWLOCK rpace_lock = SRWLOCK_INIT;
static double rpace_last_d;
static int64_t rpace_last_p;
static int rpace_have_last;
static uint64_t rpace_dropped, rpace_unpaired, rpace_gaps, rpace_overflow;
static rpace_stat rpace_all, rpace_win;
/* Slot 10 (MoveWorker): the drawn time of the frame being built, its kind and the presentation estimated for
 * it (0: none). */
static void rpace_drawn(double d, int kind, int64_t est) {
    AcquireSRWLockExclusive(&rpace_lock);
    if (rpace_count == RPACE_QUEUE) {
        rpace_head = (rpace_head + 1) % RPACE_QUEUE;
        --rpace_count;
        ++rpace_overflow;
    }
    rpace_item *it = &rpace_queue[(rpace_head + rpace_count) % RPACE_QUEUE];
    it->d = d;
    it->est = est;
    it->kind = kind;
    ++rpace_count;
    ReleaseSRWLockExclusive(&rpace_lock);
}
static unsigned rpace_bin(double x) {
    if (!(x > 0)) {
        return 0;
    }
    double b = x * 32.0;
    return b >= (double)RPACE_BINS ? RPACE_BINS : (unsigned)b;
}
static void rpace_add(rpace_stat *s, double a, double i) {
    ++s->n;
    s->sum_a += a;
    s->sum_a2 += a * a;
    s->sum_i += i;
    s->sum_j2 += (a - i) * (a - i);
    if (a < 0.05) {
        ++s->stalls;
    }
    ++s->hist_a[rpace_bin(a)];
    ++s->hist_r[rpace_bin(i > 0 ? a / i : 0)];
}
/* The main thread, at the end of a present (mid: a midstep's draw) at `now` (performance counter). */
static void rpace_present(int mid, int64_t now) {
    const int64_t step = gate_tick_hz ? rf_freq() / (int64_t)gate_tick_hz : 0;
    if (step <= 0) {
        return;
    }
    AcquireSRWLockExclusive(&rpace_lock);
    int found = 0;
    double d = 0;
    while (rpace_count) {
        const rpace_item it = rpace_queue[rpace_head];
        rpace_head = (rpace_head + 1) % RPACE_QUEUE;
        --rpace_count;
        if ((it.kind == RPACE_KIND_MID) == (mid != 0)) {
            d = it.d;
            found = 1;
            /* the calibration: how late this kind's real present came against the estimate (a tenth of a
             * second at most) */
            const int64_t late = it.est ? now - it.est : INT64_MAX;
            if (late != INT64_MAX && late < rf_freq() / 10 && late > -rf_freq() / 10) {
                const int64_t was = InterlockedCompareExchange64(&rpace_late[it.kind], 0, 0);
                InterlockedExchange64(&rpace_late[it.kind],
                                      rpace_late_n[it.kind]++ ? was + (late - was) / 8 : late);
            }
            break;
        }
        ++rpace_dropped;
    }
    if (!found) {
        ++rpace_unpaired;
    } else {
        if (rpace_have_last && now > rpace_last_p) {
            const double i = (double)(now - rpace_last_p) / (double)step, a = d - rpace_last_d;
            if ((now - rpace_last_p) * 1000 > (int64_t)RPACE_GAP_MS * rf_freq() || a < -0.5 || a > 4.0) {
                ++rpace_gaps;
            } else {
                rpace_add(&rpace_all, a, i);
                rpace_add(&rpace_win, a, i);
            }
        }
        rpace_have_last = 1;
        rpace_last_d = d;
        rpace_last_p = now;
    }
    ReleaseSRWLockExclusive(&rpace_lock);
}
/* The value (x1000) below which `permille` of a histogram's samples lie (a bin's middle). */
static unsigned rpace_pct(const uint64_t *h, uint64_t n, unsigned permille) {
    if (!n) {
        return 0;
    }
    uint64_t want = (n * permille + 999) / 1000, seen = 0;
    if (!want) {
        want = 1;
    }
    for (unsigned b = 0; b <= RPACE_BINS; b++) {
        seen += h[b];
        if (seen >= want) {
            return (unsigned)((2 * b + 1) * 1000 / 64);
        }
    }
    return (unsigned)((2 * RPACE_BINS + 1) * 1000 / 64);
}
static int rpace_stat_text(const rpace_stat *s, const char *p, char *out, size_t capacity) {
    const double n = s->n ? (double)s->n : 1.0, mean = s->sum_a / n, var = s->sum_a2 / n - mean * mean;
    status_row row = status_continue(out, capacity);
    status_key_join(&row, p, "n");
    status_append_u64(&row, s->n);
    status_key_join(&row, p, "int_x1000");
    status_append_fixed(&row, 1000.0 * s->sum_i / n, 0);
    status_key_join(&row, p, "adv_mean_x1000");
    status_append_fixed(&row, 1000.0 * mean, 0);
    status_key_join(&row, p, "adv_x1000");
    status_append_uint(&row, rpace_pct(s->hist_a, s->n, 100));
    status_append_text(&row, "/");
    status_append_uint(&row, rpace_pct(s->hist_a, s->n, 500));
    status_append_text(&row, "/");
    status_append_uint(&row, rpace_pct(s->hist_a, s->n, 900));
    status_key_join(&row, p, "adv_sd_x1000");
    status_append_fixed(&row, 1000.0 * sqrt(var > 0 ? var : 0), 0);
    status_key_join(&row, p, "speed_x1000");
    status_append_uint(&row, rpace_pct(s->hist_r, s->n, 100));
    status_append_text(&row, "/");
    status_append_uint(&row, rpace_pct(s->hist_r, s->n, 500));
    status_append_text(&row, "/");
    status_append_uint(&row, rpace_pct(s->hist_r, s->n, 900));
    status_key_join(&row, p, "judder_x1000");
    status_append_fixed(&row, 1000.0 * sqrt(s->sum_j2 / n), 0);
    status_key_join(&row, p, "stalls");
    status_append_u64(&row, s->stalls);
    return status_end(&row);
}
static int rpace_status(char *out, size_t capacity) {
    AcquireSRWLockExclusive(&rpace_lock);
    status_row row = status_begin(out, capacity);
    status_text(&row, "clock", rdisp_clock_names[rdisp_clock_mode]);
    status_u64(&row, "dropped", rpace_dropped);
    status_u64(&row, "unpaired", rpace_unpaired);
    status_u64(&row, "gaps", rpace_gaps);
    status_u64(&row, "overflow", rpace_overflow);
    status_key(&row, "auto");
    status_append_int(&row, rdisp_auto_behind);
    status_append_text(&row, "/");
    status_append_u64(&row, rdisp_auto_switches);
    status_append_text(&row, "/");
    status_append_u64(&row, rdisp_auto_smooth_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, rdisp_auto_frames);
    status_key(&row, "late_us");
    status_append_i64(&row, rpace_late_of(RPACE_KIND_STEP) * 1000000 / rf_freq());
    status_append_text(&row, "/");
    status_append_i64(&row, rpace_late_of(RPACE_KIND_RENDER) * 1000000 / rf_freq());
    status_append_text(&row, "/");
    status_append_i64(&row, rpace_late_of(RPACE_KIND_MID) * 1000000 / rf_freq());
    /* the whole run's and the window's statistics at the row's end; the row is nothing if either is */
    int n = 0;
    if (status_fits(&row)) {
        const int k = rpace_stat_text(&rpace_all, "", status_at(&row), status_room(&row));
        if (k) {
            status_counted(&row, k);
            const int w = rpace_stat_text(&rpace_win, "w_", status_at(&row), status_room(&row));
            if (w) {
                status_counted(&row, w);
                n = status_length(&row);
            }
        }
    }
    memset(&rpace_win, 0, sizeof(rpace_win));
    ReleaseSRWLockExclusive(&rpace_lock);
    return n;
}
/* gate.render_clock(mode): 'gap', 'steady' or 'smooth', before the start; afterwards the same value only. */
static int rdisp_clock_of(const char *text, size_t length) {
    if (text && length == 3 && !memcmp(text, "gap", 3)) {
        return RDISP_CLOCK_GAP;
    }
    if (text && length == 6 && !memcmp(text, "steady", 6)) {
        return RDISP_CLOCK_STEADY;
    }
    if (text && length == 6 && !memcmp(text, "smooth", 6)) {
        return RDISP_CLOCK_SMOOTH;
    }
    if (text && length == 4 && !memcmp(text, "auto", 4)) {
        return RDISP_CLOCK_AUTO;
    }
    return -1;
}
static int rdisp_clock_arm(int mode, int started) {
    if (mode != RDISP_CLOCK_GAP && mode != RDISP_CLOCK_STEADY && mode != RDISP_CLOCK_SMOOTH &&
        mode != RDISP_CLOCK_AUTO) {
        return 0;
    }
    if (started) {
        return rdisp_clock_mode == mode;
    }
    rdisp_clock_mode = mode;
    rdisp_clock_valid = 0;
    return 1;
}
