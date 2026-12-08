/* Render frames, part: configuration, the frame's interval and present time, readiness. */

/* ---- Configuration and the frame's timing ---- */

/* gate.render_pacing(mode[, background fps[, display Hz]]): before the start; afterwards the same values
 * only. The third argument is a test's (native_gate_render_display_test): the refresh rate to assume, window
 * in front. */
static int rf_pacing_arm(int mode, double background, double display, int started) {
    if (mode != RF_PACING_CLASSIC && mode != RF_PACING_EVEN && mode != RF_PACING_FRAMES &&
        mode != RF_PACING_FRONT) {
        return 0;
    }
    if (!isfinite(background) || floor(background) != background || background < 0 ||
        background > RF_FPS_MAX) {
        return 0;
    }
    if (!isfinite(display) || floor(display) != display || display < 0 || display > 1000 ||
        (display > 0 && display < RF_REFRESH_MIN)) {
        return 0;
    }
    const unsigned b = background > 0 ? (unsigned)background : RF_BACKGROUND_FPS;
    if (started) {
        return rf_pacing == mode && rf_background_fps == b && rf_refresh_test == (unsigned)display;
    }
    rf_pacing = mode;
    rf_background_fps = b;
    rf_refresh_test = (unsigned)display;
    rf_display_have = 0;
    return 1;
}
/* gate.render_frames(fps): before the start (after gate.tick_rate); afterwards only the same value. */
static int rf_configure(double fps, int started) {
    if (!isfinite(fps) || floor(fps) != fps || fps <= (double)gate_tick_hz || fps > RF_FPS_MAX) {
        return 0;
    }
    if (started) {
        return rf_fps == (unsigned)fps;
    }
    rf_fps = (unsigned)fps;
    rf_stage = "armed";
    return 1;
}
/* The frame interval: the configured cap, X4's own frame-rate limit when it is on and, with the pacing
 * 'even', the display's refresh rate and the background cap (rf_cap). */
static int64_t rf_frame_interval(void) {
    unsigned char enabled = 0;
    uint32_t limit = 0;
    if (read_local(X4P(RF_LIMIT_ENABLED), &enabled, 1) && enabled &&
        read_local(X4P(RF_LIMIT_FPS), &limit, 4)) {
        rf_x4_limit = limit ? limit : 60u;
    } else {
        rf_x4_limit = 0;
    }
    if (rf_pacing != RF_PACING_CLASSIC && GetCurrentThreadId() == main_thread) {
        rf_display_look();
    }
    rf_eff_fps = rf_cap(rf_fps, rf_x4_limit, rf_refresh, (int)rf_focused, rf_background_fps, rf_pacing);
    return rf_freq() / (int64_t)rf_eff_fps;
}
/* When the picture the current render-only frame builds is shown (the next FrameTick's start; slot 10 reads
 * it): 'classic': its start + max(interval, estimate). 'even': that when one more frame fits before the step
 * is due; a late frame: the next late frame's start, 1/60 s on; else the step's due time, no earlier than
 * this frame's end. */
static int64_t rf_present_estimate(void) {
    const int64_t ahead = rf_interval > rf_estimate ? rf_interval : rf_estimate,
                  next = rf_frame_start + ahead;
    if (rf_pacing == RF_PACING_CLASSIC) {
        return next;
    }
    if (rf_plan_due <= rf_frame_start) { /* a late frame: the next one starts 1/60 s after this one */
        const int64_t gap = rf_freq() / (int64_t)RF_BACKGROUND_FPS;
        return gap > ahead ? rf_frame_start + gap : next;
    }
    if (next + rf_estimate + (int64_t)RF_MARGIN_US * rf_freq() / 1000000 <= rf_plan_due) {
        return next;
    }
    const int64_t end = rf_frame_start + rf_estimate;
    return rf_plan_due > end ? rf_plan_due : end;
}
/* Protocol 5 is on (core/net/adaptive.h, included after this file). */
static int wire_adaptive;
/* Everything a render-only frame relies on; rf_missing names the first gap. */
static int rf_ready(void) {
    const char *missing = !rf_fps                                                             ? "off"
                          : !stats.active                                                     ? "inactive"
                          : !boot_mode || boot_phase != 3                                     ? "boot"
                          : !dt_installed                                                     ? "dt_word"
                          : !wire_lookahead && !wire_adaptive                                 ? "lookahead"
                          : portable_wire_enabled || gd_enabled || portable_native_configured ? "transport"
                          : !path_installed || !(path_options & 1) ? "serial_pathing"
                          : !gravidar_installed                    ? "radar_serial"
                          : !render_rng_installed || render_rng_mode != RENDER_RNG_SPLIT ||
                                          !InterlockedCompareExchange(&render_rng_active, 0, 0)
                                  ? "render_rng_split"
                          : !mt_installed || !InterlockedCompareExchange(&mt_active, 0, 0) ||
                                          mt_traffic.mode != MT_SYNC || mt_region.mode != MT_SYNC
                                  ? "pass_sync"
                          : !stats.issued ? "first_step"
                          : !rf_pins()    ? "pins"
                                          : NULL;
    rf_missing = missing ? missing : "-";
    InterlockedExchange(&rf_ready_flag, !missing);
    return !missing;
}
