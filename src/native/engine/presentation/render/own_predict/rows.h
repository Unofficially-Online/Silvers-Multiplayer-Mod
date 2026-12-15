/* Own predict, part: the OWN_PREDICT row, OWN_PREDICT_STATUS, and the models at a step-rate
 * switch. */

/* ---- Rows ---- */

static double opred_mean(const opred_stat *s) {
    return s->n ? s->sum / (double)s->n : 0.0;
}
static double opred_rms(const opred_stat *s) {
    return s->n ? sqrt(s->sq / (double)s->n) : 0.0;
}
static unsigned opred_ready_mask(const opred_slot *p) { /* bits 0..6 command channels, 8..13 axes */
    unsigned m = 0;
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (opred_command_ready(&p->cmd, c)) {
            m |= 1u << c;
        }
    }
    for (unsigned a = 0; a < OPRED_AXES; a++) {
        if (opred_axis_ready(&p->axis[a])) {
            m |= 1u << (8 + a);
        }
    }
    return m;
}
/* The own slot's raw= part: u (7 processed channels);v (body rates: linear x y z m/s, angular x y z
 * rad/s);lead (the shown pose against the simulated one, the same units per second of one: m,
 * rad);flight;held ranges;held states (hex mask);cursor;autopilot (1 it flies, 2 unread); sample (1 the
 * previous one held, continued; 2 held again, it stands). */
static void opred_row_raw(status_row *row, const opred_slot *p) {
    status_key(row, "raw");
    for (unsigned c = 0; status_fits(row) && c < OPRED_CHANNELS + 2 * OPRED_AXES; c++) {
        const double v = c < OPRED_CHANNELS                ? p->raw_u[c]
                         : c < OPRED_CHANNELS + OPRED_AXES ? p->raw_v[c - OPRED_CHANNELS]
                                                           : p->raw_lead[c - OPRED_CHANNELS - OPRED_AXES];
        if (c) {
            status_append_text(row, c == OPRED_CHANNELS || c == OPRED_CHANNELS + OPRED_AXES ? ";" : ",");
        }
        status_append_general(row, v, 5);
    }
    if (!status_fits(row)) {
        return;
    }
    uint32_t states = 0;
    for (unsigned b = 0; b < OPRED_STATES && b < 32; b++) {
        if (p->held.state[b]) {
            states |= 1u << b;
        }
    }
    status_append_text(row, ";");
    status_append_uint(row, p->raw_flight);
    for (unsigned r = 0; r < 7; r++) {
        status_append_text(row, r ? "," : ";");
        status_append_general(row, p->held.range[r], 3);
    }
    status_append_text(row, ";");
    status_append_hex(row, states);
    for (unsigned c = 0; c < 3; c++) {
        status_append_text(row, c ? "," : ";");
        status_append_general(row, p->held.cursor[c], 3);
    }
    status_append_text(row, ";");
    status_append_uint(row, p->raw_autopilot);
    status_append_text(row, ";");
    status_append_uint(row, p->raw_sample);
}
/* Per tick: sK=h_eff/model error landed this tick (m, rad; - when none)/lead now (m, rad)/snaps/missing
 * records. */
static int opred_row(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", opred_last_tick);
    status_uint(&row, "h", opred_horizon);
    for (unsigned i = 0; status_fits(&row) && i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        const opred_slot *p = &opred_slots[i];
        if (!p->enabled) {
            continue;
        }
        status_key_indexed(&row, "s", i + 1);
        if (!p->ready) {
            status_append_text(&row, "-");
            continue;
        }
        status_append_general(&row, p->h_eff, 2);
        if (p->checked_now) {
            status_append_text(&row, "/");
            status_append_general(&row, p->last_pos, 3);
            status_append_text(&row, "/");
            status_append_general(&row, p->last_ang, 3);
        } else {
            status_append_text(&row, "/-/-");
        }
        status_append_text(&row, "/");
        status_append_general(&row, p->lead_now_pos, 3);
        status_append_text(&row, "/");
        status_append_general(&row, p->lead_now_ang, 3);
        status_append_text(&row, "/");
        status_append_u64(&row, p->snaps);
        status_append_text(&row, "/");
        status_append_u64(&row, p->missing_now);
    }
    for (unsigned i = 0; status_fits(&row) && i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        const opred_slot *p = &opred_slots[i];
        if (!p->enabled || !p->own || !p->raw_valid) {
            continue;
        }
        opred_row_raw(&row, p);
        break; /* one own slot */
    }
    return status_end(&row);
}
/* The mode, the presentation's counts, the follow counts and the rules. */
static void opred_status_head(status_row *row) {
    status_text(row, "mode",
                opred_mode == OPRED_OBSERVE   ? "observe"
                : opred_mode == OPRED_PRESENT ? "present"
                : opred_mode == OPRED_SWAP    ? "swap"
                                              : "off");
    status_int(row, "armed", opred_armed);
    status_uint(row, "horizon", opred_horizon);
    status_uint(row, "cap", opred_cap);
    status_uint(row, "delay", pilot_delay);
    status_uint(row, "tau_ms", opred_tau_ms);
    status_int(row, "others", opred_others);
    status_u64(row, "frames", opred_frames);
    status_u64(row, "tick", opred_last_tick);
    status_text(row, "stage", opred_stage);
    status_i64(row, "failures", opred_failures);
    status_u64(row, "present_calls", opred_present_calls);
    status_u64(row, "present_applied", opred_present_applied);
    status_u64(row, "present_restored", opred_present_restored);
    status_u64(row, "present_lost", opred_present_lost);
    status_u64(row, "present_refused", opred_present_refused);
    status_u64(row, "present_stale", opred_present_stale);
    status_u64(row, "present_previous", opred_present_previous);
    status_u64(row, "present_thread", opred_present_thread);
    const uint64_t follow[9] = {opred_follow_written, opred_follow_restored, opred_follow_eye,
                                opred_follow_rdisp,   opred_follow_outside,  opred_follow_parent,
                                opred_follow_table,   opred_follow_cached,   opred_follow_replaced};
    status_key(row, "follow");
    for (unsigned f = 0; f < 9; f++) {
        if (f) {
            status_append_text(row, "/");
        }
        status_append_u64(row, follow[f]);
    }
    if (status_fits(row)) {
        status_int(row, "stop_rule", opred_stop_rule);
        status_int(row, "turns_rule", opred_turns_rule);
        status_int(row, "zones_rule", opred_zones_rule);
        status_int(row, "smooth_rule", opred_smooth_rule);
        status_int(row, "ramp_rule", opred_ramp_rule);
    }
    if (status_fits(row) && opred_present_catchup) {
        status_u64(row, "present_catchup", opred_present_catchup);
    }
}
/* A slot's counts ("sK: own=.. carried=.. ", ending in a space), then the own slot's frame steps and
 * turn jerk. */
static void opred_status_counts(status_row *row, const opred_slot *p, unsigned i) {
    status_separate(row);
    status_append_text(row, "s");
    status_append_uint(row, i + 1);
    status_append_text(row, ":");
    status_uint(row, "own", p->own);
    status_u64(row, "samples", p->samples);
    status_u64(row, "predictions", p->predictions);
    status_u64(row, "checked", p->checked);
    status_general(row, "h_eff", p->h_eff, 2);
    status_u64(row, "snaps", p->snaps);
    status_u64(row, "bounded", p->bounded);
    status_u64(row, "suspends", p->suspends);
    status_u64(row, "missing", p->missing);
    status_u64(row, "actions", p->actions);
    status_u64(row, "edges", p->edges);
    status_u64(row, "nonfinite", p->nonfinite);
    status_u64(row, "stale", p->stale);
    status_u64(row, "stopped", p->stopped);
    status_fixed(row, "cap", p->cap, 0);
    status_u64(row, "capped", p->capped);
    status_key(row, "clear");
    status_append_u64(row, p->clear[0]);
    status_append_text(row, "/");
    status_append_u64(row, p->clear[1]);
    status_append_text(row, "/");
    status_append_u64(row, p->clear[2]);
    status_key(row, "distrusts");
    status_append_u64(row, p->distrusts);
    status_append_text(row, "/");
    status_append_u64(row, p->distrusted);
    status_u64(row, "carried", p->carried);
    status_append_text(row, " ");
    if (p->own && status_fits(row)) {
        status_append_text(row, "frame_steps=");
        status_append_u64(row, p->frame_n);
        status_append_text(row, "/");
        status_append_u64(row, p->frame_still);
        status_append_text(row, "/");
        status_append_general(row, p->frame_n ? p->frame_sum / (double)p->frame_n : 0.0, 4);
        status_append_text(row, "/");
        status_append_general(row, p->frame_max, 4);
        status_append_text(row, " frame_turn_jerk=");
        status_append_u64(row, p->frame_jerk_n);
        status_append_text(row, "/");
        status_append_general(
                row, p->frame_jerk_n ? 1000.0 * sqrt(p->frame_jerk_sq / (double)p->frame_jerk_n) : 0.0, 3);
        status_append_text(row, "/");
        status_append_general(row, 1000.0 * p->frame_jerk_max, 3);
        status_append_text(row, " ");
    }
}
/* A slot's resets, its ready masks and samples, and its rate models' errors. */
static void opred_status_models(status_row *row, const opred_slot *p) {
    if (status_fits(row)) {
        status_append_text(row, "resets=");
    }
    for (unsigned r = 0; status_fits(row) && r < OPRED_RESETS; r++) {
        if (r) {
            status_append_text(row, ",");
        }
        status_append_text(row, opred_reset_names[r]);
        status_append_text(row, ":");
        status_append_u64(row, p->resets[r]);
    }
    if (status_fits(row)) {
        status_hex_digits(row, "ready", opred_ready_mask(p), 4);
        status_u64(row, "command", p->cmd.samples);
        status_key(row, "axes");
        for (unsigned a = 0; a < 6; a++) {
            if (a) {
                status_append_text(row, ",");
            }
            status_append_u64(row, p->axis[a].samples);
        }
        status_key(row, "refused");
        for (unsigned a = 0; a < 6; a++) {
            if (a) {
                status_append_text(row, ",");
            }
            status_append_u64(row, p->axis[a].refused);
        }
    }
    /* rate=drawn/ready masks, rerr=per axis RMS h-step error: axis model/rate model/constant velocity */
    if (status_fits(row)) {
        unsigned ready = 0;
        for (unsigned a = 0; a < OPRED_AXES; a++) {
            if (opred_rate_ready(&p->rate[a])) {
                ready |= 1u << a;
            }
        }
        status_key(row, "rate");
        status_append_hex_digits(row, p->rate_mask, 2);
        status_append_text(row, "/");
        status_append_hex_digits(row, ready, 2);
        status_key(row, "rerr");
        for (unsigned a = 0; a < OPRED_AXES && status_fits(row); a++) {
            const opred_rate *r = &p->rate[a];
            if (a) {
                status_append_text(row, ",");
            }
            status_append_general(row, sqrt(fmax(r->err[0], 0)), 3);
            status_append_text(row, "/");
            status_append_general(row, sqrt(fmax(r->err[1], 0)), 3);
            status_append_text(row, "/");
            status_append_general(row, sqrt(fmax(r->err[2], 0)), 3);
        }
    }
}
/* A slot's errors per prediction kind, its lead, and the model's error histogram. */
static void opred_status_errors(status_row *row, const opred_slot *p) {
    static const char *kinds[PREDICT_KINDS] = {"model", "dead", "none", "display"};
    for (unsigned k = 0; status_fits(row) && k < PREDICT_KINDS; k++) {
        status_key(row, kinds[k]);
        status_append_general(row, opred_mean(&p->pos[k]), 4);
        status_append_text(row, "/");
        status_append_general(row, opred_rms(&p->pos[k]), 4);
        status_append_text(row, "/");
        status_append_general(row, p->pos[k].max, 4);
        status_append_text(row, ",");
        status_append_general(row, opred_mean(&p->ang[k]), 4);
        status_append_text(row, "/");
        status_append_general(row, opred_rms(&p->ang[k]), 4);
        status_append_text(row, "/");
        status_append_general(row, p->ang[k].max, 4);
    }
    if (status_fits(row)) {
        status_key(row, "lead");
        status_append_general(row, opred_mean(&p->lead_pos), 4);
        status_append_text(row, "/");
        status_append_general(row, opred_rms(&p->lead_pos), 4);
        status_append_text(row, "/");
        status_append_general(row, p->lead_pos.max, 4);
        status_append_text(row, ",");
        status_append_general(row, opred_mean(&p->lead_ang), 4);
        status_append_text(row, "/");
        status_append_general(row, opred_rms(&p->lead_ang), 4);
        status_append_text(row, "/");
        status_append_general(row, p->lead_ang.max, 4);
        status_key(row, "hist");
    }
    for (unsigned b = 0; status_fits(row) && b < OPRED_BUCKETS; b++) {
        if (b) {
            status_append_text(row, ",");
        }
        status_append_u64(row, p->pos[PREDICT_MODEL].bucket[b]);
    }
}
static int opred_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    opred_status_head(&row);
    uint64_t steps = 0, swaps = 0, solved = 0;
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        steps += opred_slots[i].suit_ticks;
        swaps += opred_slots[i].suit_swaps;
        solved += opred_slots[i].suit_solver;
    }
    status_text(&row, "suit", opred_suit_names[opred_suit_mode]);
    status_append_text(&row, "/");
    status_append_u64(&row, steps);
    status_append_text(&row, "/");
    status_append_u64(&row, swaps);
    status_append_text(&row, "/");
    status_append_u64(&row, solved);
    for (unsigned i = 0; status_fits(&row) && i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        const opred_slot *p = &opred_slots[i];
        if (!p->enabled) {
            continue;
        }
        opred_status_counts(&row, p, i);
        opred_status_models(&row, p);
        opred_status_errors(&row, p);
    }
    return status_end(&row);
}

/* ---- The models at a step-rate switch ---- */

/* The dynamic step rate (core/tick_rate.h) switched from from_hz to to_hz at a step boundary (main thread,
 * before the step's FrameTick): the models' per-step values to the new step, f = new dt / old dt. The axis
 * model v' = a v + b u + c (a first-order step) becomes a^f with the same fixed point ((b, c) scaled by (1 -
 * a^f) / (1 - a)); the rate model's step dv = w0 dv_prev + w1 (target - v) takes w0^f and 1 - (1 - w1)^f; the
 * envelopes (largest change per step) and the last step's change scale by f. Rates (per second) and poses
 * stay. The RLS fits go on from there and forget the rest. */
static __attribute__((unused)) void opred_rate_switched(unsigned from_hz, unsigned to_hz) {
    if (!from_hz || !to_hz || from_hz == to_hz) {
        return;
    }
    const double f = (double)from_hz / (double)to_hz;
    for (unsigned s = 0; s < PILOT_SLOTS; s++) {
        opred_slot *p = &opred_slots[s];
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            opred_axis *a = &p->axis[i];
            const double a0 = a->w[0];
            if (a0 > 0 && a0 < 1) {
                const double a1 = pow(a0, f), k = (1 - a1) / (1 - a0);
                a->w[0] = a1;
                for (unsigned j = 1; j < OPRED_AXIS_DIM; j++) {
                    a->w[j] *= k;
                }
            }
            a->envelope[0] *= f;
            a->envelope[1] *= f;
            opred_rate *r = &p->rate[i];
            if (r->w[0] > 0 && r->w[0] < 1) {
                r->w[0] = pow(r->w[0], f);
            }
            if (r->w[1] > 0 && r->w[1] < 1) {
                r->w[1] = 1 - pow(1 - r->w[1], f);
            }
            r->envelope[0] *= f;
            r->envelope[1] *= f;
            p->end_dv[i] *= f;
        }
    }
}
