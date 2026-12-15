/* Shared display clock state. Keep one instance for C and Rust. */

static const char *const rdisp_clock_names[5] = {"gap", "steady", "smooth", "auto", "best"};
static int rdisp_clock_mode = RDISP_CLOCK_BEST;
static int rdisp_clock_valid, rdisp_judder_valid;
static int64_t rdisp_clock_base, rdisp_judder_last_p;
static uint64_t rdisp_clock_n, rdisp_clock_resets, rdisp_judder_last_n, rdisp_judder_n, rdisp_judder_stalls,
        rdisp_judder_skips;
static double rdisp_judder_last_d, rdisp_judder_sum2, rdisp_judder_max;
static double rdisp_smooth_d;
static int64_t rdisp_smooth_p;
static int rdisp_auto_behind;
static uint64_t rdisp_auto_switches, rdisp_auto_smooth_frames, rdisp_auto_frames;

/* Score both candidates against actual presentations. Dwell and a 20% margin prevent rapid switches. */
#define RBEST_WEIGHT (1.0 / 256.0)
#define RBEST_MARGIN 0.8
#define RBEST_DWELL 600u
static volatile LONG rdisp_best_pick, rdisp_best_rebase; /* The frame thread reads the main thread's pick. */
static uint64_t rdisp_best_frames[2]; /* slot 10 */
static double rbest_ms[2], rbest_last_d[2]; /* the main thread, under rpace_lock */
static int64_t rbest_last_p;
static int rbest_have;
static uint64_t rbest_since, rbest_switches, rbest_n;
