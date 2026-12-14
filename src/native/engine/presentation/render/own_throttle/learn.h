/* Own throttle, part: learning once per tick. The fits' samples, the speed slope and the levels. */

/* ---- Learning, once per tick in the probe's frame ---- */

/* Does the record touch the setpoint other than by a held key? */
static int othr_record_events(const pstk_record *r, int *stop, int *wheel, float *wheel_value, int *axis,
                              float *axis_value, int *edges) {
    *stop = *wheel = *axis = *edges = 0;
    *wheel_value = *axis_value = 0.0f;
    for (unsigned i = 0; r && i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        float f;
        memcpy(&f, &e->value, 4);
        if (e->kind == PSTK_ACTION && e->id == OTHR_ID_STOP) {
            ++*stop;
        } else if (e->kind == PSTK_RANGE && e->id == OTHR_ID_WHEEL && isfinite(f) && fabs(f) >= OTHR_ZERO) {
            ++*wheel;
            *wheel_value = f;
        } else if (e->kind == PSTK_RANGE && e->id == OTHR_ID_AXIS && isfinite(f)) {
            ++*axis;
            *axis_value = f;
        } else if (e->kind == PSTK_STATE &&
                   (e->id == OTHR_ID_ACCELERATE || e->id == OTHR_ID_DECELERATE ||
                    e->id == OTHR_ID_FULL_FORWARD || e->id == OTHR_ID_FULL_REVERSE ||
                    e->id == OTHR_ID_BOOST || e->id == OTHR_ID_INVERT || e->id == OTHR_ID_MATCH)) {
            ++*edges;
        }
    }
    return *stop || *wheel || *axis || *edges;
}
static int othr_inside(double s, const othr_bank *b) {
    return s > (double)b->lo + OTHR_ZERO && s < (double)b->hi - OTHR_ZERO;
}
static void othr_learn(unsigned slot, uint64_t T, const othr_bank *b, const opred_held *before,
                       const opred_held *after) {
    if (!othr_prev_valid || othr_prev_tick + 1 != T) {
        return;
    }
    const othr_bank *p = &othr_prev;
    if (othr_abstain(p) != OTHR_ABSTAINS || othr_abstain(b) != OTHR_ABSTAINS) {
        return;
    }
    pstk_record r;
    const int have = opred_record_applied(slot, T, &r);
    int stop, wheel, axis, edges;
    float wv, av;
    othr_record_events(have ? &r : NULL, &stop, &wheel, &wv, &axis, &av, &edges);
    const double s0 = p->s, s1 = b->s, delta = s1 - s0, dt = othr_tick_dt();
    double x[OTHR_DIM];
    const int key0 = othr_held_state(before, OTHR_ID_ACCELERATE) -
                     othr_held_state(before, OTHR_ID_DECELERATE),
              key1 = othr_held_state(after, OTHR_ID_ACCELERATE) - othr_held_state(after, OTHR_ID_DECELERATE),
              full = othr_held_state(before, OTHR_ID_FULL_FORWARD) ||
                     othr_held_state(after, OTHR_ID_FULL_FORWARD);
    const int clean = fabs(s0) >= OTHR_ZERO && fabs(s1) >= OTHR_ZERO && othr_sign(s0) == othr_sign(s1) &&
                      othr_inside(s0, p) && othr_inside(s1, b) &&
                      !(b->hold_until > 0 && p->hold_until == b->hold_until && delta == 0.0);
    /* A held key, no edge and no other input this tick. */
    if (key0 && key0 == key1 && !full && !stop && !wheel && !axis && !edges && clean) {
        othr_key_x(p->m, s0, x);
        othr_fit_learn(&othr_fits[key0 > 0 ? OTHR_FIT_UP : OTHR_FIT_DOWN], 4, x, delta / (double)key0, delta);
    }
    /* One wheel step, no key. */
    if (wheel == 1 && !key0 && !key1 && !full && !stop && !axis && !edges && clean) {
        othr_wheel_x(s0, x);
        othr_fit_learn(&othr_fits[OTHR_FIT_WHEEL], 3, x, delta / (double)wv, delta);
    }
    /* The axis, alone. */
    if (axis == 1 && !key0 && !key1 && !full && !stop && !wheel && !edges && othr_inside(s1, b)) {
        othr_axis_x(av, x);
        othr_fit_learn(&othr_fits[OTHR_FIT_AXIS], 2, x, s1, delta);
    }
    /* vfunc33's place: in a key ramp desired is level with the setpoint (after the key step) or a step behind
     * (before). */
    if (key0 && key0 == key1 && !stop && !wheel && !axis && !edges && fabs(delta) > 1e-6) {
        if (fabs((double)b->desired - s1) < 1e-7) {
            ++othr_order[0];
        } else if (fabs((double)b->desired - s0) < 1e-7) {
            ++othr_order[1];
        }
    }
    /* The smoothing rule against the bank, and the end-to-end step of the motion path (the HUD's run from
     * T-1) against own_predict's model error for that channel. */
    {
        const double e = (double)b->smoothed - othr_smoothed(p->smoothed, b->desired, b->up, b->down, dt);
        othr_smooth_err += OPRED_SLOW * (e * e - othr_smooth_err);
        ++othr_smooth_samples;
    }
    {
        const double now = othr_now();
        othr_run q;
        othr_run_start(&q, p, before, now > 0 ? now - dt : 0.0);
        othr_tick(&q, have ? &r : NULL, dt, othr_order_b());
        const double e = (double)b->smoothed - q.smoothed;
        othr_motion_err += OPRED_SLOW * (e * e - othr_motion_err);
        ++othr_motion_samples;
    }
}
/* The fraction's slope per segment, from the HUD's answer of this tick and own_predict's simulated forward
 * speed. */
static unsigned othr_segment(double f) {
    return f < 0 ? 0u : f < 1 ? 1u : f < 2 ? 2u : 3u;
}
static int othr_forward_sim(unsigned slot, uint64_t tick, double *v) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const opred_slot *p = &opred_slots[slot - 1];
    const opred_entry *e = &p->ring[tick % OPRED_RING];
    if (!p->enabled || e->tick != tick || !e->valid || !e->rates_valid || !isfinite(e->rates[2])) {
        return 0;
    }
    *v = e->rates[2];
    return 1;
}
static void othr_learn_slope(unsigned slot, uint64_t T) {
    const othr_obs *o = &othr_obs_ring[T % OTHR_RING], *q = &othr_obs_ring[(T - 1) % OTHR_RING];
    double v, w;
    if (!o->valid || o->tick != T || !othr_forward_sim(slot, T, &v)) {
        return;
    }
    const unsigned seg = othr_segment(o->actual);
    double slope = NAN;
    if (seg == 1 && v > 5.0 && o->actual > 0.02 && o->actual < 0.98) {
        slope = o->actual / v;
    } else if (seg == 0 && v < -5.0) {
        slope = o->actual / v;
    } else if (q->valid && q->tick == T - 1 && othr_segment(q->actual) == seg &&
               othr_forward_sim(slot, T - 1, &w) && fabs(v - w) > 1.0) {
        slope = (o->actual - q->actual) / (v - w);
    }
    if (!isfinite(slope) || slope <= 0) {
        return;
    }
    othr_slope[seg] = othr_slope_known[seg] ? othr_slope[seg] + 0.2 * (slope - othr_slope[seg]) : slope;
    othr_slope_known[seg] = 1;
}
/* The simulation's boost / travel by tick: the HUD's answers, forward-filled over ticks it did not ask. */
static void othr_level_note(unsigned ch, uint64_t tick, unsigned char state) {
    othr_level *l = &othr_levels[ch][tick % OTHR_RING];
    l->tick = tick;
    l->state = state;
    l->valid = 1;
}
static int othr_level_at(unsigned ch, uint64_t tick, unsigned char *state) {
    for (unsigned back = 0; back < OTHR_RING / 2 && back <= tick; back++) {
        const othr_level *l = &othr_levels[ch][(tick - back) % OTHR_RING];
        if (l->valid && l->tick == tick - back) {
            *state = l->state;
            return 1;
        }
    }
    return 0;
}
