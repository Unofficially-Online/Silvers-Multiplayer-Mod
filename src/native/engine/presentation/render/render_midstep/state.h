/* Render midstep, part: X4's functions it calls, the pins, the state, the pins' check and
 * configuration. */

#include "presentation/render/render_midstep/c_shared.h"

/* rmid_installed is the gate's (core/gate/state.h; a Rust static when the gate is Rust). */
static int rmid_armed, rmid_restored = 1, rmid_pins_checked, rmid_failed;
static volatile LONG rmid_active, rmid_state, rmid_failures;
static unsigned char *rmid_page;
static HANDLE rmid_ready_event, rmid_flipped_event, rmid_timer;
static const char *rmid_stage = "off", *rmid_why = "-", *rmid_skip = "-";
/* MoveWorker side */
static uint64_t rmid_tick = UINT64_MAX; /* the step of the last midstep (one per step) */
static int64_t rmid_step_start; /* the step's FrameTick start (main thread, before the release) */
/* rmid_period (the steps' period, a moving mean, QPC units; the main thread writes): read by the display
 * clock. */
static int64_t rmid_due, rmid_estimate; /* the draw's due time; the MoveWorker's cost (moving mean) */
static uint64_t rmid_steps, rmid_frames, rmid_cancels;
static uint64_t rmid_skip_ready, rmid_skip_join, rmid_skip_busy, rmid_skip_streamline, rmid_skip_throttle,
        rmid_skip_gfx, rmid_skip_late, rmid_skip_off;
/* adaptive: the steps' own busy time (main thread, at the step's start), the midstep's cost (MoveWorker) */
static volatile LONG64 rmid_busy_us, rmid_busy_mean_us,
        rmid_step_mid_us; /* rmid_window_mean_us: core/gate.c (the display clock reads it) */
static uint64_t rmid_skip_budget, rmid_skip_behind, rmid_predict_us, rmid_busy_notes;
static uint64_t rmid_slack_frames, rmid_behind_frames, rmid_due_gap,
        rmid_anchor_gap; /* pacing 'even' / 'frames' (rmid_fits_paced, rmid_due_plan) */
static uint64_t
        rmid_front_frames; /* 'front': drawn by the window in front on the PC that holds the session back */
static uint64_t rmid_window[RMID_RATE_MAX],
        rmid_window_sum_us; /* the last second's step periods (main thread) */
static unsigned rmid_window_n, rmid_window_at, rmid_window_size;
static uint64_t rmid_mw_us, rmid_mw_sum_us, rmid_mw_max_us, rmid_slot10_us, rmid_slot10_sum_us, rmid_park_us,
        rmid_park_sum_us, rmid_park_max_us;
static unsigned rmid_cameras;
static double rmid_s_last, rmid_s_sum;
/* main thread side */
static int rmid_draw_pending;
/* The step ended before its midstep picture was due: the picture stays flipped and is drawn at its due time
 * by the gate's waits on the main thread (rmid_draw_due), at the latest before the next FrameTick. */
static int rmid_deferred;
static uint64_t rmid_deferred_draws, rmid_deferred_forced;
/* The stride's phases: with native_gate_pass_stride 2 every second step carries the passes and is much
 * longer, so the period and the display unit are kept per phase; the step that begins takes its own phase's,
 * the gap's render-only frames after it the next phase's (rmid_unit_gap). */
#include "presentation/render/render_midstep/c_kept_phases.h"
static uint64_t rmid_step_index;
static unsigned rmid_phases(void) {
    return mt_stride > 1 && mt_stride <= RMID_PHASES ? mt_stride : 1;
}

static uint64_t rmid_flips, rmid_draws, rmid_draw_late, rmid_draw_late_us_max, rmid_flip_us, rmid_flip_sum_us,
        rmid_draw_us, rmid_draw_sum_us, rmid_early_done;
static uint64_t rmid_waits, rmid_wait_ready, rmid_wait_done, rmid_wait_timeout, rmid_wait_foreign;
/* presents (main thread) */
static int64_t rmid_last_present;
static uint64_t rmid_presents[3], rmid_hist[RMID_BINS + 1], rmid_hist_win[RMID_BINS + 1],
        rmid_interval_max_us, rmid_interval_win_max_us, rmid_interval_n, rmid_interval_win_n;
static uint64_t rmid_interval_sum_us, rmid_interval_win_sum_us, rmid_win_steps, rmid_win_frames;
static uint64_t rmid_step_period_sum_us, rmid_step_period_n, rmid_step_period_max_us;
static int64_t rmid_last_step_start;
static SRWLOCK rmid_present_lock =
        SRWLOCK_INIT; /* the main thread notes, the probe (MoveWorker) reads and resets the window */

/* ---- Pins and configuration ---- */

static int rmid_fail(const char *why) {
    if (!strcmp(rmid_why, "-")) {
        rmid_why = why;
    }
    rmid_stage = "failed";
    rmid_failed = 1;
    InterlockedIncrement(&rmid_failures);
    return 0;
}
#include "presentation/render/render_midstep/c_kept_pins.h"
/* gate.render_midstep(on): before the start (after gate.render_frames); afterwards the same value only. */
static int rmid_configure(int on, int started) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (started) {
        return rmid_armed == on;
    }
    if (on && !rf_fps) {
        return 0;
    }
    rmid_armed = on;
    rmid_stage = on ? "armed" : "off";
    return 1;
}
