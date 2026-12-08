/* Pilot native, part: 'native' mode's cursor steering and handlers, run inside a flight-control window or
 * restated with their input side only. */

/* ---- (5) Cursor steering ---- */

/* Cursor and direct mouse steering, with flight control for its body. */
static void pstk_cursor(void *controller);
static void pnat_cursor(void *controller) {
    if (pnat_mode == PNAT_MODE_STOCK) {
        pstk_cursor(controller);
        return;
    }
    InterlockedIncrement64(&pnat_cursor_calls);
    /* Without a window X4's body runs with flight control 0, and so it zeroes the steering. */
    if (!pnat_window_ok()) {
        pnat_fn.cursor_original(controller);
        return;
    }
    volatile unsigned char *flight = PNAT_U8(PNAT_FLIGHT);
    *flight = 1;
    InterlockedIncrement64(&pnat_windows);
    __try {
        pnat_fn.cursor_original(controller);
    } __finally {
        *flight = 0;
    }
}

/* ---- (4) Handlers in a flight-control window ---- */

/* The window form runs X4's handler with flight control. A broken precondition fails the session. */
static int pnat_handler_ok(void) {
    if (pnat_window_ok()) {
        return 1;
    }
    pnat_async_fail("input_precondition");
    return 0;
}
static void pnat_state_window(int id, unsigned char active) { /* 0xf FULLFORWARD */
    if (!pnat_handler_ok()) {
        return;
    }
    volatile unsigned char *flight = PNAT_U8(PNAT_FLIGHT);
    *flight = 1;
    InterlockedIncrement64(&pnat_windows);
    __try {
        pnat_fn.state_handler(id, active);
    } __finally {
        *flight = 0;
    }
}
static void pnat_range_window(int id, float value) { /* 4 THROTTLE */
    if (!pnat_handler_ok()) {
        return;
    }
    volatile unsigned char *flight = PNAT_U8(PNAT_FLIGHT);
    *flight = 1;
    InterlockedIncrement64(&pnat_windows);
    __try {
        pnat_fn.range_handler(id, value);
    } __finally {
        *flight = 0;
    }
}

/* ---- (4) Handlers restated: only the input side of X4's body ---- */

/* States 0xd ACCELERATE and 0xe DECELERATE: the key flag and the ramp base only. X4's press also resets the
 * occupied ship's engine factors. */
static void pnat_state_accel(int id, unsigned char active) {
    if (!pnat_handler_ok() || *PNAT_U8(PNAT_THROTTLE_LOCK)) {
        return;
    }
    *PNAT_F32(PNAT_BASE_SETPOINT) = *PNAT_F32(PNAT_SETPOINT);
    *PNAT_U8(id == 0xd ? PNAT_KEY_ACCEL : PNAT_KEY_DECEL) = active;
    if (!active && fabsf(*PNAT_F32(PNAT_AXIS_LAST)) < 0.0001f) {
        *(volatile double *)(X4B(pnat_base, PNAT_HOLD)) = -1.0;
    }
}
/* State 0x10 FULLREVERSE: the throttle step only, without X4's autopilot stop, highway brake, stop-activity
 * event or engine reset. */
static void pnat_state_reverse(int id, unsigned char active) {
    (void)id;
    if (!pnat_handler_ok() || *PNAT_U8(PNAT_THROTTLE_LOCK)) {
        return;
    }
    volatile unsigned char *held = PNAT_U8(PNAT_KEY_REVERSE);
    if (!active) {
        if (*held) {
            pnat_fn.throttle(-*PNAT_F32(PNAT_SETPOINT), 0, 0, 1);
            *held = 0;
        }
    } else if (!*held) {
        pnat_fn.throttle(-1.0f - *PNAT_F32(PNAT_SETPOINT), 0, 0, 1);
        *held = 1;
    }
}
/* Range 10 MOUSEWHEEL: X4's throttle step, without its feedback or engine reset. */
static void pnat_range_wheel(int id, float value) {
    (void)id;
    if (!pnat_handler_ok() || *PNAT_U8(PNAT_THROTTLE_LOCK) || fabsf(value) < 0.0001f) {
        return;
    }
    unsigned char *config = NULL;
    float step = 0;
    if (!read_local(X4B(pnat_base, PNAT_CONFIG), &config, 8) || !config ||
        !read_local(config + 0x6c, &step, 4)) {
        pnat_async_fail("wheel_config");
        return;
    }
    *PNAT_F32(PNAT_BASE_SETPOINT) = *PNAT_F32(PNAT_SETPOINT);
    pnat_fn.throttle(value * step * 0.008333334f, 1, 1, 0);
}
/* Action 0x7b STOP: throttle to zero, full stop, match speed off. No SETA cancel, autopilot stop, highway
 * brake or engine call. */
static void pnat_action_stop(int id) {
    (void)id;
    if (!pnat_handler_ok() || *PNAT_U8(PNAT_THROTTLE_LOCK)) {
        return;
    }
    pnat_fn.throttle(-*PNAT_F32(PNAT_SETPOINT), 0, 1, 0);
    *PNAT_U8(PNAT_FULL_STOP) = 1;
    pnat_fn.match_reset();
}
