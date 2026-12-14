/* Own throttle, part: the probe's frame once per admitted tick, and its OWN_THROTTLE row. */

/* ---- The probe's frame, once per admitted tick ---- */

/* The bank as tick T left it, the held key, and what the HUD's latest call showed against the simulation's
 * answer (hud= its tick: T when the HUD ran before the probe's frame, T-1 when after it, as live in slot 6),
 * with that tick's calls and the range of the simulated and shown m/s over them (calls=, range=). Every N
 * ticks (native_gate_own_throttle_rows = N). */
static int othr_row(const othr_bank *b, int key, uint64_t T, char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", T);
    status_general(&row, "s", b->s, 4);
    status_general(&row, "desired", b->desired, 4);
    status_general(&row, "smoothed", b->smoothed, 4);
    status_int(&row, "key", key);
    if (status_fits(&row) && othr_last.tick && othr_last.tick + 1 >= T) {
        status_u64(&row, "hud", othr_last.tick);
        status_general(&row, "shown", othr_last.s_shown, 4);
        status_key(&row, "targeted");
        status_append_general(&row, othr_last.t_sim, 4);
        status_append_text(&row, "/");
        status_append_general(&row, othr_last.t_shown, 4);
        status_key(&row, "boost");
        status_append_int(&row, othr_last.b_sim);
        status_append_text(&row, "/");
        status_append_int(&row, othr_last.b_shown);
        status_key(&row, "travel");
        status_append_int(&row, othr_last.tr_sim);
        status_append_text(&row, "/");
        status_append_int(&row, othr_last.tr_shown);
        status_key(&row, "actual");
        status_append_general(&row, othr_last.actual_sim, 4);
        status_append_text(&row, "/");
        status_append_general(&row, othr_last.actual_shown, 4);
        status_key(&row, "mps");
        status_append_general(&row, othr_last.mps_sim, 6);
        status_append_text(&row, "/");
        status_append_general(&row, othr_last.mps_shown, 6);
        status_general(&row, "dv", othr_last.dv, 3);
        status_uint(&row, "calls", othr_last.calls);
        status_key(&row, "range");
        status_append_general(&row, othr_last.mps_lo, 6);
        status_append_text(&row, "..");
        status_append_general(&row, othr_last.mps_hi, 6);
        status_append_text(&row, "/");
        status_append_general(&row, othr_last.shown_lo, 6);
        status_append_text(&row, "..");
        status_append_general(&row, othr_last.shown_hi, 6);
        status_key(&row, "response");
        status_append_int(&row, othr_last.resp);
        status_append_text(&row, "/");
        status_append_general(&row, othr_last.resp_target, 4);
    } else {
        status_text(&row, "hud", "-");
    }
    return status_end(&row);
}
/* Learn from tick T (the bank after it and the record it applied); returns a row's length when one is due
 * (rows), 0 when none, -1 refused. */
static int othr_frame(uint64_t T, char *row, size_t capacity, const char **why) {
    *why = "-";
    if (!othr_armed) {
        *why = "not_armed";
        return -1;
    }
    if (!T || (othr_frames && T <= othr_prev_tick)) {
        *why = "tick";
        return -1;
    }
    const unsigned k = othr_slot;
    const double now = othr_now();
    if (now > 0 && othr_last_now > 0 && now > othr_last_now && othr_frames && T == othr_prev_tick + 1) {
        othr_dt = now - othr_last_now;
    }
    othr_last_now = now;
    opred_held before, after;
    othr_held_at(k, T - 1, &before);
    othr_held_at(k, T, &after);
    othr_bank b;
    const othr_bank last = othr_prev;
    const int had = othr_prev_valid && othr_prev_tick + 1 == T;
    const int readable = othr_bank_get(k, &b);
    if (readable && pilot_slot_present(k, T)) {
        othr_learn(k, T, &b, &before, &after);
        othr_prev = b;
        othr_prev_valid = 1;
    } else {
        othr_prev_valid = 0;
    }
    othr_prev_tick = T;
    othr_held = after;
    othr_held_tick = T;
    const uint64_t h = othr_last.tick; /* the HUD's latest call: T before this frame, T-1 after it */
    if (h && h > othr_seen_tick && h + 1 >= T) {
        othr_learn_slope(k, h);
        for (unsigned ch = 0; ch < OTHR_CHANNELS; ch++) {
            othr_confirm(ch, k, h);
        }
        othr_seen_tick = h;
    }
    ++othr_frames;
    /* A row while something moves: the HUD shown what the simulation does not yet, a key held, the bank's
     * throttle changed. */
    const int key = othr_held_state(&after, OTHR_ID_ACCELERATE) - othr_held_state(&after, OTHR_ID_DECELERATE);
    const int moved =
            readable && (!had || b.s != last.s || b.desired != last.desired || b.smoothed != last.smoothed);
    int n = 0;
    (void)moved;
    if (othr_rows && T % othr_rows == 0 && readable && (n = othr_row(&b, key, T, row, capacity)) > 0) {
        ++othr_rows_written;
    }
    return n;
}
