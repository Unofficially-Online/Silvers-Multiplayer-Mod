/* Mouse look belongs to the local capture record. Keep the counters on the capture thread.
 * The display reads the two aligned totals and the last sampled view. */
#include "diagnostics/status_builder.h" /* this C row writer stays in the all-Rust DLL too */
static struct {
    int sum_on, now_on, spread_on;
    volatile LONG64 pictures, carried, early, late;
    volatile double closed[2];
    const char *stage;
    volatile double total[2];
    unsigned samples[2];
    double sum[2], last[2], absolute[2], dropped[2];
    uint64_t hist[2][5], steps, merged, appended, zero_last[2], nonfinite;
    double sim_yaw, sim_pitch;
    uint64_t sim_tick;
} pflook = {.stage = "off"};

#ifndef X4MP_RUST_PILOT_STOCK
/* Return 1 for a merge, -1 on overflow, 0 for a new event. A context edge clears the walking bank. */
static int pflook_merge(unsigned id, float f) {
    for (unsigned i = pstk_build.count; i-- > 0;) {
        pstk_event *event = &pstk_build.events[i];
        if (event->kind == PSTK_SPACE && event->id == PFOOT_CONTEXT) {
            break;
        }
        if (event->kind == PSTK_RANGE && event->id == id) {
            float old;
            memcpy(&old, &event->value, 4);
            const float sum = old + f;
            if (!isfinite(sum)) {
                return -1;
            }
            memcpy(&event->value, &sum, 4);
            return 1;
        }
    }
    return 0;
}
#endif
static int pflook_note(unsigned id, uint32_t value) {
    float f;
    memcpy(&f, &value, 4);
    if ((id != 7 && id != 8) || !isfinite(f)) {
        return 0;
    }
    const unsigned a = id - 7;
    ++pflook.samples[a];
    pflook.sum[a] += (double)f;
    pflook.last[a] = f;
    pflook.total[a] = pflook.total[a] + (double)f;
    const int result = pflook.sum_on ? pflook_merge(id, f) : 0;
    if (result > 0) {
        ++pflook.merged;
        return 1;
    }
    if (result < 0) {
        ++pflook.nonfinite;
    } else {
        ++pflook.appended;
    }
    return 0;
}
static void pflook_close(void) {
    int any = 0;
    for (unsigned a = 0; a < 2; ++a) {
        const unsigned n = pflook.samples[a];
        if (!n) {
            continue;
        }
        any = 1;
        ++pflook.hist[a][n > 5 ? 4 : n - 1];
        pflook.absolute[a] += fabs(pflook.sum[a]);
        pflook.dropped[a] += fabs(pflook.sum[a] - pflook.last[a]);
        if (pflook.last[a] == 0.0 && pflook.sum[a] != 0.0) {
            ++pflook.zero_last[a];
        }
        pflook.samples[a] = 0;
        pflook.sum[a] = pflook.last[a] = 0.0;
    }
    if (any) {
        ++pflook.steps;
    }
    pflook.closed[0] = pflook.total[0];
    pflook.closed[1] = pflook.total[1];
}
static int pflook_now(void) {
    return pflook.sum_on && pflook.now_on;
}
static int pflook_pending(double out[2]) {
    out[0] = out[1] = 0.0;
    if (!pflook_now()) {
        return 0;
    }
    for (unsigned a = 0; a < 2; ++a) {
        const double v = pflook.total[a] - pflook.closed[a];
        out[a] = isfinite(v) ? v : 0.0;
    }
    return 1;
}
static int pflook_arm(int mode, int started) {
    if (mode != 0 && mode != 1 && mode != 3 && mode != 5) {
        return 0;
    }
    if (started) {
        return pflook.sum_on == ((mode & 1) != 0) && pflook.now_on == (mode == 3) &&
               pflook.spread_on == (mode == 5);
    }
    pflook.sum_on = (mode & 1) != 0;
    pflook.now_on = mode == 3;
    pflook.spread_on = mode == 5;
    pflook.stage = mode == 5 ? "spread" : mode == 3 ? "now" : mode ? "sum" : "count";
    pflook.pictures = pflook.carried = pflook.early = pflook.late = 0;
    pflook.closed[0] = pflook.closed[1] = 0.0;
    memset(pflook.hist, 0, sizeof(pflook.hist));
    memset(pflook.absolute, 0, sizeof(pflook.absolute));
    memset(pflook.dropped, 0, sizeof(pflook.dropped));
    memset(pflook.zero_last, 0, sizeof(pflook.zero_last));
    memset(pflook.samples, 0, sizeof(pflook.samples));
    memset(pflook.sum, 0, sizeof(pflook.sum));
    memset(pflook.last, 0, sizeof(pflook.last));
    pflook.total[0] = pflook.total[1] = 0.0;
    pflook.steps = pflook.merged = pflook.appended = pflook.nonfinite = 0;
    return 1;
}
static int pflook_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", pflook.stage);
    status_u64(&row, "steps", pflook.steps);
    status_key(&row, "hist");
    for (unsigned a = 0; a < 2; ++a) {
        if (a) {
            status_append_char(&row, ',');
        }
        for (unsigned i = 0; i < 5; ++i) {
            if (i) {
                status_append_char(&row, '/');
            }
            status_append_u64(&row, pflook.hist[a][i]);
        }
    }
    status_fixed(&row, "abs", pflook.absolute[0], 3);
    status_append_char(&row, ',');
    status_append_fixed(&row, pflook.absolute[1], 3);
    status_fixed(&row, "dropped", pflook.dropped[0], 3);
    status_append_char(&row, ',');
    status_append_fixed(&row, pflook.dropped[1], 3);
    status_key(&row, "dropped_pct");
    for (unsigned a = 0; a < 2; ++a) {
        if (a) {
            status_append_char(&row, ',');
        }
        const double sum = pflook.absolute[a];
        status_append_fixed(&row, sum > 0 ? 100.0 * pflook.dropped[a] / sum : 0.0, 1);
    }
    status_u64(&row, "zero_last", pflook.zero_last[0]);
    status_append_char(&row, ',');
    status_append_u64(&row, pflook.zero_last[1]);
    status_u64(&row, "merged", pflook.merged);
    status_u64(&row, "appended", pflook.appended);
    status_u64(&row, "nonfinite", pflook.nonfinite);
    status_fixed(&row, "total", pflook.total[0], 3);
    status_append_char(&row, ',');
    status_append_fixed(&row, pflook.total[1], 3);
    if (pflook.spread_on) {
        status_i64(&row, "spread_pictures", pflook.pictures);
        status_i64(&row, "carried", pflook.carried);
        status_i64(&row, "early", pflook.early);
        status_i64(&row, "late", pflook.late);
        status_uint(&row, "slot", pstk_capture_slot ? pstk_capture_slot : 1u);
    }
    return status_end(&row);
}
