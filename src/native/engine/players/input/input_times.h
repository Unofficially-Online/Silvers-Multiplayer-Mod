/* Input times: where an own input's time goes, from the moment X4 reads the device to the step that uses it.
 * Marks each capture tick's stages (keys, mouse, capture, send, permit) by the performance counter, and at
 * the apply adds the intervals to histograms of 0.5 ms bins up to 800 ms. A measurement: it reads the clock
 * only.
 * Turn on: always with native_gate_pilot_stock; the probe asks for the INPUT_TIMES row every 600 steps.
 * Limits: a ring of 64 ticks; the histograms are cleared at each row.
 * History: docs/native/history/input_times.md */

/* Entry points.
 *   itime_mark(stage, tick)   as each stage happens: pilot_stock (keys, mouse, capture), core/net/adaptive.h
 *                             (permit, send), presentation/render/render_frames.h (send); main or UI thread
 *   itime_start()             core/gate.c: the start of each admitted step
 *   itime_apply(c)            players/input/pilot_native.h: the own record of capture tick c is replayed
 *   itime_status(out, size, delay)   input_times_lua gate.input_times_status: the row; clears the histograms
 * The row: delay= (steps from capture to apply), n= (inputs), then each interval's p10/p50/p90 in ms. */

/* ---- Stages and intervals ---- */

#define ITIME_RING 64u
#define ITIME_BINS 1600u
enum {
    ITIME_KEYS,
    ITIME_MOUSE,
    ITIME_CAPTURE,
    ITIME_SEND,
    ITIME_PERMIT,
    ITIME_STAGES
};
enum {
    ITIME_PERIOD,
    ITIME_KEYS_CAPTURE,
    ITIME_MOUSE_CAPTURE,
    ITIME_CAPTURE_SEND,
    ITIME_SEND_PERMIT,
    ITIME_PERMIT_START,
    ITIME_START_APPLY,
    ITIME_ALL,
    ITIME_SPANS
};
static const char *const itime_names[ITIME_SPANS] = {"period",       "keys_capture", "mouse_capture",
                                                     "capture_send", "send_permit",  "permit_start",
                                                     "start_apply",  "all"};
typedef struct {
    uint64_t tick;
    int64_t at[ITIME_STAGES];
} itime_row;

/* ---- State ---- */

static itime_row itime_rows[ITIME_RING];
static uint16_t itime_bins[ITIME_SPANS][ITIME_BINS];
static uint32_t itime_counts[ITIME_SPANS];
static int64_t itime_start_at, itime_frequency;
static int64_t itime_now_override; /* tests */

/* ---- The clock ---- */

static int64_t itime_now(void) {
    LARGE_INTEGER t;
    if (itime_now_override) {
        return itime_now_override;
    }
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

/* ---- Marks and intervals ---- */

/* The first mark of a stage counts (a resent permit, a second dispatch of the frame). */
static void itime_mark(unsigned stage, uint64_t tick) {
    itime_row *r = &itime_rows[tick % ITIME_RING];
    if (r->tick != tick) {
        memset(r, 0, sizeof(*r));
        r->tick = tick;
    }
    if (!r->at[stage]) {
        r->at[stage] = itime_now();
    }
}
static void itime_start(void) {
    itime_start_at = itime_now();
}
static void itime_span(unsigned span, int64_t from, int64_t to) {
    if (!from || !to) {
        return;
    }
    if (!itime_frequency) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        itime_frequency = f.QuadPart ? f.QuadPart : 1;
    }
    int64_t bin = to > from ? (to - from) * 2000 / itime_frequency : 0;
    if (bin >= (int64_t)ITIME_BINS) {
        bin = ITIME_BINS - 1;
    }
    if (itime_bins[span][bin] < UINT16_MAX) {
        ++itime_bins[span][bin];
        ++itime_counts[span];
    }
}
/* The own record captured at c is replayed now. */
static void itime_apply(uint64_t c) {
    const itime_row *r = &itime_rows[c % ITIME_RING], *before = &itime_rows[(c - 1) % ITIME_RING];
    if (!c || r->tick != c || !r->at[ITIME_CAPTURE]) {
        return;
    }
    const int64_t *a = r->at, now = itime_now();
    if (before->tick == c - 1) {
        itime_span(ITIME_PERIOD, before->at[ITIME_CAPTURE], a[ITIME_CAPTURE]);
    }
    itime_span(ITIME_KEYS_CAPTURE, a[ITIME_KEYS], a[ITIME_CAPTURE]);
    itime_span(ITIME_MOUSE_CAPTURE, a[ITIME_MOUSE], a[ITIME_CAPTURE]);
    itime_span(ITIME_CAPTURE_SEND, a[ITIME_CAPTURE], a[ITIME_SEND]);
    itime_span(ITIME_SEND_PERMIT, a[ITIME_SEND], a[ITIME_PERMIT]);
    itime_span(ITIME_PERMIT_START, a[ITIME_PERMIT], itime_start_at);
    itime_span(ITIME_START_APPLY, itime_start_at, now);
    itime_span(ITIME_ALL, a[ITIME_CAPTURE], now);
}

/* ---- The row ---- */

/* The middle of the bin that holds the share, ms; -1 with no sample. */
static double itime_share(unsigned span, unsigned percent) {
    const uint32_t want = (itime_counts[span] * percent + 99u) / 100u;
    uint32_t seen = 0;
    if (!itime_counts[span]) {
        return -1.0;
    }
    for (unsigned i = 0; i < ITIME_BINS; i++) {
        if ((seen += itime_bins[span][i]) >= (want ? want : 1u)) {
            return 0.5 * i + 0.25;
        }
    }
    return 0.5 * ITIME_BINS;
}
static int itime_status(char *out, size_t capacity, unsigned delay) {
    int n = snprintf(out, capacity, "delay=%u n=%u", delay, itime_counts[ITIME_ALL]);
    for (unsigned s = 0; n > 0 && (size_t)n < capacity && s < ITIME_SPANS; s++) {
        n += snprintf(out + n, capacity - (size_t)n, " %s=%.2f/%.2f/%.2f", itime_names[s], itime_share(s, 10),
                      itime_share(s, 50), itime_share(s, 90));
    }
    memset(itime_bins, 0, sizeof(itime_bins));
    memset(itime_counts, 0, sizeof(itime_counts));
    return n > 0 && (size_t)n < capacity ? n : 0;
}
