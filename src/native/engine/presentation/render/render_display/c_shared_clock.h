/* Shared display clock state. Keep one instance for C and Rust. */

static const char *const rdisp_clock_names[4] = {"gap", "steady", "smooth", "auto"};
static int rdisp_clock_mode, rdisp_clock_valid, rdisp_judder_valid;
static int64_t rdisp_clock_base, rdisp_judder_last_p;
static uint64_t rdisp_clock_n, rdisp_clock_resets, rdisp_judder_last_n, rdisp_judder_n, rdisp_judder_stalls,
        rdisp_judder_skips;
static double rdisp_judder_last_d, rdisp_judder_sum2, rdisp_judder_max;
static double rdisp_smooth_d;
static int64_t rdisp_smooth_p;
static int rdisp_auto_behind;
static uint64_t rdisp_auto_switches, rdisp_auto_smooth_frames, rdisp_auto_frames;
