/* Render frames, part: the gap between two steps, with its permits, the planner's loop and the step
 * boundary. */

/* ---- The gap: permits, planning, the step boundary ---- */

/* Protocol 5 (core/net/adaptive.h, included after this file): the gap runs the same way over the adaptive
 * permits; their schedule, epochs and pings stay that module's. */
static uint64_t adapt_ready;
static unsigned adapt_drain(char *reply, size_t capacity);
static void adapt_resend(uint64_t completed, ULONGLONG now);
static int adapt_held(uint64_t tick);
static unsigned adapt_take(uint64_t tick);
static unsigned adapt_quiet_check(void);
static unsigned adapt_frame(const char *packet, size_t length, char *reply, size_t capacity);
static unsigned rf_wire_drain(char *reply, size_t capacity) {
    return wire_adaptive ? adapt_drain(reply, capacity) : lookahead_drain(reply, capacity);
}
static void rf_wire_resend(ULONGLONG now) {
    if (wire_adaptive) {
        adapt_resend(stats.completed, now);
    } else {
        lookahead_resend(stats.completed, now);
    }
}
static int rf_wire_held(uint64_t tick) {
    return wire_adaptive ? adapt_held(tick) : lookahead_held(tick);
}
/* The step's permit taken: 0, else the stop reason. */
static unsigned rf_wire_take(uint64_t tick) {
    if (wire_adaptive) {
        unsigned taken = adapt_take(tick);
        if (taken == 1) {
            if (!rf_gap_frames) {
                ++adapt_ready;
            }
            return 0;
        }
        if (taken) {
            return taken - 1; /* the schedule's own stop (190/191) */
        }
    } else if (lookahead_take(tick)) {
        if (!rf_gap_frames) {
            ++lookahead_ready;
        }
        return 0;
    }
    rf_fail("permit");
    return RF_STOP_REASON;
}
/* The step's due time: its pace deadline, or now when nothing would hold it. */
static int64_t rf_due(int64_t now) {
    if (!gate_tick_pace) {
        return now;
    }
    int64_t deadline = gate_pace_peek(&gate_pace, now, rf_freq(), gate_tick_hz);
    return deadline && deadline > now ? deadline : now;
}
/* Between a step's report and the next step: 0 = the permit for completed+1 is taken (step now),
 * RF_STARTED = a render-only frame ran, otherwise the stop reason. */
static unsigned rf_admit(tick_fn original, void *frame, unsigned char loading, char *reply, size_t capacity) {
    uint64_t want = stats.completed + 1;
    int pass_marked = 0;
    for (;;) {
        ULONGLONG ms = GetTickCount64();
        if (closed_window()) {
            return 6;
        }
        if (ms - rf_gap_started > timeout_ms) {
            return 7;
        }
        rmid_draw_due(0); /* a midstep picture whose step ended before its due time (render_midstep.h) */
        unsigned reason = rf_wire_drain(reply, capacity);
        if (reason) {
            return reason;
        }
        /* As the waits (lookahead_wait, adapt_wait): only while the step's permit is missing. With it held,
         * the window's later reports are in flight, not lost. */
        if (!rf_wire_held(want)) {
            rf_wire_resend(ms);
        }
        double drift = fabs(*(double *)(X4P(GAME_RVA)) - stats.game);
        if (drift > stats.wait_game_delta) {
            stats.wait_game_delta = drift;
        }
        if (drift > 0) {
            return 5;
        }
        int64_t now = rf_qpc(), at = 0;
        int late = 0;
        rf_plan_in in = {rf_wire_held(want),
                         now,
                         rf_due(now),
                         rf_last_start,
                         rf_interval,
                         rf_estimate + (int64_t)RF_MARGIN_US * rf_freq() / 1000000,
                         rf_pacing == RF_PACING_CLASSIC ? 0 : rf_freq() / (int64_t)RF_BACKGROUND_FPS};
        /* Only a permit the gap waited for sets the phase: one held at the first look was in time, however
         * late the look. */
        if (!in.held) {
            rf_inputs_missing = 1;
        } else if (rf_inputs_missing && !rf_inputs_at) {
            rf_inputs_at = now;
        }
        int plan = rf_plan(&in, &at, &late);
        if (plan == RF_PLAN_STEP) {
            gate_pace_inputs_at = rf_inputs_at;
            return rf_wire_take(want);
        }
        if (at > now) {
            pass_marked = 0;
            swatch_wait();
            rf_poll(at);
            swatch_waited();
            continue;
        } /* diagnostics/watches/step_watch.h: a wait, never a hang */
        /* A gap opens only with both passes parked (rf_pass_running); inside a gap they are held. */
        if (!rf_gap && rf_pass_running()) {
            ++rf_pass_live;
            if (!pass_marked) {
                swatch_mark(SWATCH_PASS, (unsigned char)InterlockedCompareExchange(&swatch_loading, 0, 0));
                pass_marked = 1;
            }
            rf_poll(now + rf_freq() / 2000);
            continue;
        }
        rf_plan_due = in.due;
        stall_before_render(ms, ms - rf_gap_started,
                            !in.held); /* the waiting HUD (presentation/ui/stall_ui.h) */
        return rf_render(original, frame, loading, late, at + in.estimate - in.due);
    }
}
/* At the step boundary (report built): seal and send it, then plan. Without the preconditions
 * this is lookahead_frame (protocol 5: adapt_frame) exactly. */
static unsigned rf_boundary(tick_fn original, void *frame, unsigned char loading, const char *packet,
                            size_t length, char *reply, size_t capacity, LARGE_INTEGER ft_begin) {
    /* A joiner before its handover takes its steps as fast as they come, without render-only frames in
     * between. */
    if (!rf_ready() || join_catching_up()) {
        ++rf_not_ready;
        return wire_adaptive ? adapt_frame(packet, length, reply, capacity)
                             : lookahead_frame(packet, length, reply, capacity);
    }
    if (wire_adaptive) {
        unsigned quiet = adapt_quiet_check();
        if (quiet) {
            return quiet;
        }
    }
    if (!lookahead_seal(stats.completed, packet, length, blob_proposal)) {
        return 56;
    }
    itime_mark(ITIME_SEND, stats.completed);
    lookahead_send_new(stats.completed, GetTickCount64());
    rf_interval = rf_frame_interval();
    if (!rf_estimate) {
        rf_estimate = rf_interval / 2; /* until the first frame is measured */
    }
    rf_gap_started = GetTickCount64();
    rf_ft_begin = ft_begin;
    rf_gap_frames = 0;
    rf_inputs_at = 0;
    rf_inputs_missing = 0;
    memcpy(&rf_game_bits, X4P(GAME_RVA), 8);
    memcpy(&rf_real_bits, X4P(REAL_RVA), 8);
    memcpy(&rf_unpaused_bits, X4P(RF_UNPAUSED), 8);
    unsigned reason = rf_admit(original, frame, loading, reply, capacity);
    if (reason == RF_STARTED) {
        return reason;
    }
    if (!rf_close_gap() && !reason) {
        reason = RF_STOP_REASON;
    }
    return reason;
}
/* Counted once per admitted step (both paths). */
static void rf_step_counted(void) {
    if (!rf_fps) {
        return;
    }
    ++rf_steps;
    rf_last_gap = rf_gap_frames;
    if (rf_gap_frames > rf_max_gap) {
        rf_max_gap = rf_gap_frames;
    }
    ++rf_hist[rf_gap_frames < 4 ? rf_gap_frames : 4];
    if (!rf_gap_frames && rf_estimate > (int64_t)RF_ESTIMATE_MIN_US * rf_freq() / 1000000) {
        rf_estimate -= rf_estimate / RF_ESTIMATE_FADE; /* none drawn: tried again in time */
    }
    rf_gap_frames = 0;
}
