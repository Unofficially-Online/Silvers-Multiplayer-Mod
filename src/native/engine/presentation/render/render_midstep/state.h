/* Render midstep, part: X4's functions it calls, the pins, the state, the pins' check and
 * configuration. */

/* ---- Declared ahead ---- */

static void
dclk_main_restore(void); /* display_clock.h: the main thread's game time and render delta back after a draw */

/* ---- State ---- */

/* X4's functions the module calls (resolved at the install; the tests put their own in). */
static struct {
    rmid_void_fn flush, begin;
    rmid_ptr_fn reset, destroy, prepass;
    rmid_draw_fn draw;
    rmid_present_fn present;
} rmid_fn;
static void rmid_resolve(void) {
    rmid_fn.flush = (rmid_void_fn)(X4P(RMID_FLUSH));
    rmid_fn.begin = (rmid_void_fn)(X4P(RMID_BEGIN));
    rmid_fn.reset = (rmid_ptr_fn)(X4P(RMID_RESET));
    rmid_fn.destroy = (rmid_ptr_fn)(X4P(RMID_DESTROY));
    rmid_fn.prepass = (rmid_ptr_fn)(X4P(RMID_PREPASS));
    rmid_fn.draw = (rmid_draw_fn)(X4P(RMID_DRAW));
    rmid_fn.present = (rmid_present_fn)(X4P(RMID_PRESENT));
}
static const struct {
    unsigned rva, size;
    const char *sha;
} rmid_pin_table[] = {
        {0x12ae880u, 0x3bu,
         "02748ba22d4c53a82384140c4ee44690a0c3212bf547da92c82865cd6b490cf3"}, /* main loop: frameInFlight, the wait, the timeout test */
        {0xfa3384u, 0x105u,
         "825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"}, /* FrameTick: publish, flip, destroy queue, release, draw, present */
        {0xef461au, 0x67u,
         "ad944ff0be6943247e98465b048a2558cb489b56d175d5c91649130f010f162c"}, /* MoveWorker: game time sync, scratch, camera pre-pass */
        {0x97a160u, 0xdeu,
         "2c9ca21614cb973bf3dbf263aeda926d5709fb084e0acc29f0930a24715b56f6"}, /* the camera pre-pass */
        {0xfa2d9bu, 0x4eu,
         "7e94f1a8acd60dadbf6d602a33878f8436c69f7ee5ab174e224cae0ab065251b"}}; /* FrameTick: Streamline's frame token */
static int rmid_armed, rmid_installed, rmid_restored = 1, rmid_pins_checked, rmid_failed;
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
static int64_t rmid_period_ph[RMID_PHASES], rmid_unit_ph[RMID_PHASES]; /* main thread */
static volatile LONG64 rmid_period_cur; /* the running step's own phase's period (0: the mean) */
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
static int rmid_pins(void) {
    if (!rmid_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(rmid_pin_table) / sizeof(*rmid_pin_table); i++) {
            ok = hash_ok(X4P(rmid_pin_table[i].rva), rmid_pin_table[i].size, rmid_pin_table[i].sha);
            if (!ok) {
                rmid_why = i == 0   ? "pin_main_loop"
                           : i == 1 ? "pin_frametick"
                           : i == 2 ? "pin_moveworker"
                           : i == 3 ? "pin_prepass"
                                    : "pin_frame_token";
            }
        }
        rmid_pins_checked = ok ? 1 : -1;
    }
    return rmid_pins_checked == 1;
}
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
