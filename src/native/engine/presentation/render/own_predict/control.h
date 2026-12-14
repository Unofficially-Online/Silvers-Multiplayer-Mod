/* Own predict, part: arming, the delay that follows the plan and the step rate, and the per-tick
 * frame. The C build (Rust: predictions_arm.rs, horizons_set.rs, frames_compute.rs). */

/* ---- Arming, the delay, the per-tick frame ---- */

static int opred_arm(int mode, int others, unsigned tau_ms, unsigned cap, const char **why) {
    *why = "-";
    if (opred_armed) {
        if (mode == opred_mode && others == opred_others && tau_ms == opred_tau_ms && cap == opred_cap &&
            stats.active) {
            return 1;
        }
        *why = "armed_differently";
        return 0;
    }
    if (mode != OPRED_OBSERVE && mode != OPRED_PRESENT && mode != OPRED_SWAP) {
        *why = "mode";
        return 0;
    }
    if (tau_ms > OPRED_TAU_MAX_MS || cap < 1 || cap > OPRED_HORIZON_MAX || (others != 0 && others != 1)) {
        *why = "range";
        return 0;
    }
    if (!stats.active || stats.issued) {
        *why = "after_first_tick";
        return 0;
    }
    if (!pilot_armed || pilot_source != PILOT_SOURCE_WIRE || !pilot_delay) {
        *why = "needs_wire_pilot";
        return 0;
    }
    if (!pnat_armed || pnat_mode != PNAT_MODE_STOCK || !pstk_capturing) {
        *why = "needs_stock_capture";
        return 0;
    }
    if (stats.slot < 1 || stats.slot > pilot_slot_count || stats.slot > PILOT_SLOTS ||
        pstk_capture_slot != stats.slot || !(pstk_slot_mask >> (stats.slot - 1) & 1u)) {
        *why = "own_slot_not_stock";
        return 0;
    }
    if (predict_armed) {
        *why = "pilot_predict_armed";
        return 0;
    }
    if (mode != OPRED_OBSERVE && (!render_rng_installed || render_rng_mode != RENDER_RNG_SPLIT)) {
        *why = "present_without_render_split";
        return 0;
    }
    if (mode != OPRED_OBSERVE && (!predict_pins() || !rdisp_pins())) {
        *why = "present_pins";
        return 0;
    }
    memset(opred_slots, 0, sizeof(opred_slots));
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        opred_slot *p = &opred_slots[i];
        p->own = i + 1 == stats.slot;
        p->enabled = (pstk_slot_mask >> i & 1u) && (p->own || others);
        opred_command_reset(&p->cmd);
        for (unsigned a = 0; a < OPRED_AXES; a++) {
            opred_axis_reset(&p->axis[a]);
            opred_rate_reset(&p->rate[a]);
        }
    }
    opred_mode = mode;
    opred_others = others;
    opred_tau_ms = tau_ms;
    opred_cap = cap;
    opred_horizon = pilot_delay < cap ? pilot_delay : cap;
    if (opred_horizon > OPRED_HORIZON_MAX) {
        opred_horizon = OPRED_HORIZON_MAX;
    }
    opred_frames = opred_last_tick = 0;
    opred_failures = 0;
    opred_open = 0;
    memset(opred_open_at, 0, sizeof(opred_open_at));
    opred_present_calls = opred_present_applied = opred_present_restored = opred_present_lost =
            opred_present_refused = 0;
    opred_present_stale = opred_present_previous = opred_present_thread = 0;
    opred_follow_written = opred_follow_restored = opred_follow_eye = opred_follow_rdisp =
            opred_follow_outside = 0;
    opred_follow_parent = opred_follow_table = opred_follow_cached = opred_follow_replaced = 0;
    opred_armed = 1;
    opred_stage = "armed";
    return 1;
}
/* An adaptive plan replaced the delay armed at the menu (kmax+2): the horizon follows, or the ship would be
 * drawn up to the cap ahead whatever the real delay is. Arrives with tick 0's permits, before any prediction.
 * */
static void opred_delay_adopted(void) {
    if (!opred_armed) {
        return;
    }
    unsigned h = pilot_delay < opred_cap ? pilot_delay : opred_cap;
    opred_horizon = h > OPRED_HORIZON_MAX ? OPRED_HORIZON_MAX : h;
}
/* The delay that follows the step rate (players/input/pilot_early.h): the horizon reaches the record captured
 * in this step; the drawn lead goes there by OPRED_RAMP a step as ever. */
static void opred_delay_follows(uint64_t tick) {
    if (!pilot_delay_of) {
        return;
    }
    unsigned h = pilot_delay_for(tick);
    if (h > opred_cap) {
        h = opred_cap;
    }
    if (h > OPRED_HORIZON_MAX) {
        h = OPRED_HORIZON_MAX;
    }
    if (h) {
        opred_horizon = h;
    }
}
/* Once per admitted tick on the MoveWorker (slot 6), after this tick's stock capture. */
static int opred_frame(uint64_t tick, const char **why) {
    *why = "-";
    if (!opred_armed) {
        *why = "not_armed";
        return 0;
    }
    if (!tick || tick <= opred_last_tick || pstk_frame_tick != tick) {
        *why = "tick";
        return 0;
    }
    if (opred_open) {
        InterlockedIncrement64(&opred_failures);
        opred_stage = "frame_in_render";
        *why = "open";
        return 0;
    }
    opred_delay_follows(tick);
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        opred_slot *p = &opred_slots[i];
        /* The previous tick's shown block, for a render-only frame on the other bank. */
        if (p->ready) {
            memcpy(p->prev_floats, p->sim_floats, sizeof(p->prev_floats));
            p->prev_valid = 1;
        } else {
            p->prev_valid = 0;
        }
        /* Absent (hot join): nobody steers it before its handover, so nothing to predict or present; it
         * starts afresh at H. */
        if (p->enabled && !pilot_slot_present(i + 1, tick)) {
            if (p->object) {
                opred_reset(p, OPRED_RESETS); /* not counted: no cause of the prediction's own */
            }
            p->ready = 0;
            p->object = NULL;
            p->parent = NULL;
            continue;
        }
        if (p->enabled) {
            opred_slot_frame(i, tick);
        }
    }
    opred_last_tick = tick;
    ++opred_frames;
    if (!InterlockedCompareExchange64(&opred_failures, 0, 0)) {
        opred_stage = "live"; /* a counted failure keeps its name for the stop row */
    }
    return 1;
}
