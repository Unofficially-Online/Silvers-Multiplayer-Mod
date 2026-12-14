/* Render frames, part: the planner and the pacing cap (both pure), the state, the pins, the clocks and
 * the display's look. */

/* ---- The plan ---- */

/* Pure: STEP when the step is due (or nothing fits before it and the permit is here), RENDER with the
 * earliest start otherwise; late=1 when that frame does not fit before the deadline (waiting for a permit). A
 * late frame keeps late_interval from the previous frame when that is the longer one (0: the interval). */
static int rf_plan(const rf_plan_in *in, int64_t *at, int *late) {
    int64_t next = in->last_start + in->interval;
    if (next < in->now) {
        next = in->now;
    }
    *at = next;
    *late = 0;
    if (next + in->estimate <= in->due) {
        return RF_PLAN_RENDER;
    }
    if (in->held) {
        return RF_PLAN_STEP;
    }
    if (in->late_interval > in->interval) {
        next = in->last_start + in->late_interval;
        if (next < in->now) {
            next = in->now;
        }
        *at = next;
    }
    *late = 1;
    return RF_PLAN_RENDER;
}

/* ---- The pacing cap ---- */

static int rf_pacing = RF_PACING_EVEN;
static unsigned rf_background_fps = RF_BACKGROUND_FPS, rf_refresh, rf_focused = 1,
                rf_refresh_test; /* rf_refresh_test (test only): the refresh rate to assume */
/* Pure: the frames a second for the configured cap, X4's limit (0: off), the display's refresh rate (0:
 * unknown) and the focus. */
static unsigned rf_cap(unsigned fps, unsigned x4_limit, unsigned refresh, int focused, unsigned background,
                       int pacing) {
    if (x4_limit && x4_limit < fps) {
        fps = x4_limit;
    }
    if (pacing != RF_PACING_CLASSIC) {
        if (refresh >= RF_REFRESH_MIN && refresh < fps) {
            fps = refresh;
        }
        if (!focused && background && background < fps) {
            fps = background;
        }
    }
    return fps ? fps : 1;
}

/* ---- State (main thread unless noted) ---- */

static unsigned rf_fps;
static char rf_reply[GATE_PERMIT_MAX];
static int rf_masked, rf_gap, rf_dt_zero, rf_held_traffic, rf_held_region, rf_restored = 1, rf_failed;
static unsigned char *rf_table;
static void *rf_saved[RF_SLOTS];
static unsigned rf_masked_count;
static uint64_t rf_game_bits, rf_real_bits, rf_unpaused_bits;
static ULONGLONG rf_gap_started;
static LARGE_INTEGER rf_ft_begin;
static int64_t rf_last_start, rf_estimate, rf_frame_start, rf_interval,
        rf_gap_first; /* rf_gap_first: the gap's first render-only frame (render_display.h) */
static int64_t
        rf_inputs_at; /* the first look that held the step's permit after one that did not (gate_pace_slip) */
static int rf_inputs_missing;
static volatile LONG rf_ready_flag; /* the last boundary's rf_ready() (read in slot 10) */
static uint64_t rf_steps, rf_frames, rf_gap_frames, rf_last_gap, rf_max_gap, rf_hist[5], rf_late,
        rf_late_us_max, rf_not_ready, rf_holds;
static uint64_t rf_period_us, rf_period_sum_us, rf_period_max_us, rf_main_us, rf_main_sum_us, rf_mw_us,
        rf_mw_frames, rf_slot10_r_us, rf_slot10_step_us, rf_slot10_r_calls;
static int64_t rf_mw_started;
static unsigned rf_eff_fps, rf_x4_limit;
static int64_t rf_plan_due; /* the step's due time as the planner saw it at the current frame's start */
static volatile LONG64 rf_failures;
static const char *rf_stage = "off", *rf_missing = "unchecked", *rf_why = "-";

/* ---- Pins, clocks and the display ---- */

/* What a render-only frame relies on in X4.exe 9.00 (checked once, before the first one). */
static const struct {
    unsigned rva, size;
    const char *sha;
} rf_pin_table[] = {
        {0xfa3304u, 17u,
         "162af07c7a600edb4c7a1f47009becee5352b78352f17522013e7a0a9125139e"}, /* FrameTick: dt from the word, no advance at dt <= 0 */
        {0xef4681u, 62u,
         "32056c7aba60c3f7345284bb1f620971c0120dc433c135ecf3367d04dc84db20"}, /* MoveWorker: slots 0..16, a NULL entry skipped */
        {0xef46bfu, 28u,
         "924be6fc0dcb5d566e6582cf2a23670bdef8828ae2c55238c16832b79dfafaf4"}}; /* MoveWorker: sound step only on a later game time */
static int rf_pins_checked;
static int rf_pins(void) {
    if (!rf_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(rf_pin_table) / sizeof(*rf_pin_table); i++) {
            ok = hash_ok(X4P(rf_pin_table[i].rva), rf_pin_table[i].size, rf_pin_table[i].sha);
        }
        rf_pins_checked = ok ? 1 : -1;
    }
    return rf_pins_checked == 1;
}
static int rf_fail(const char *why) {
    if (!strcmp(rf_why, "-")) {
        rf_why = why;
    }
    rf_stage = "failed";
    rf_failed = 1;
    InterlockedIncrement64(&rf_failures);
    return 0;
}
static int64_t rf_qpc(void) {
    LARGE_INTEGER n;
    QueryPerformanceCounter(&n);
    return n.QuadPart;
}
static int64_t rf_freq(void) {
    static LARGE_INTEGER f;
    if (!f.QuadPart) {
        QueryPerformanceFrequency(&f);
    }
    return f.QuadPart;
}
static uint64_t rf_us(int64_t ticks) {
    int64_t f = rf_freq();
    return ticks > 0 && f ? (uint64_t)(ticks * 1000000 / f) : 0;
}
/* The game window's display (main thread): its refresh rate and whether the window is in front; looked up
 * every RF_REFRESH_MS. No window (a test, a headless host): unknown, focused. */
static BOOL CALLBACK rf_window_of(HWND window, LPARAM out) {
    RECT r;
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetClientRect(window, &r) ||
        r.right - r.left < 320 || r.bottom - r.top < 200) {
        return TRUE;
    }
    *(HWND *)out = window;
    return FALSE;
}
static ULONGLONG rf_display_looked;
static int rf_display_have;
static void rf_display_look(void) {
    const ULONGLONG now = GetTickCount64();
    if (rf_display_have && now - rf_display_looked < RF_REFRESH_MS) {
        return;
    }
    rf_display_looked = now;
    rf_display_have = 1;
    if (rf_refresh_test) {
        rf_refresh = rf_refresh_test;
        rf_focused = 1;
        return;
    } /* a test's display: that rate, the window in front */
    HWND window = NULL;
    EnumThreadWindows(GetCurrentThreadId(), rf_window_of, (LPARAM)&window);
    if (!window) {
        rf_refresh = 0;
        rf_focused = 1;
        return;
    }
    HWND front = GetForegroundWindow();
    DWORD pid = 0;
    if (front) {
        GetWindowThreadProcessId(front, &pid);
    }
    rf_focused = front && pid == GetCurrentProcessId();
    MONITORINFOEXW info;
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    DEVMODEW mode;
    memset(&mode, 0, sizeof(mode));
    mode.dmSize = sizeof(mode);
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
    rf_refresh = monitor && GetMonitorInfoW(monitor, (MONITORINFO *)&info) &&
                                 EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)
                         ? (unsigned)mode.dmDisplayFrequency
                         : 0;
}
