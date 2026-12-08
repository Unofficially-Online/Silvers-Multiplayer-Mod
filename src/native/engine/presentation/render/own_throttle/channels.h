/* Own throttle, part: boost and travel. The simulation's level, then the window's intents. */

/* ---- Boost and travel: the simulation's level, then the window's intents ---- */

/* The intent a record carries for a channel, folded in order: returns 1 and the level after it. */
static int othr_intent(unsigned ch, const pstk_record *r, int toggle, unsigned char before,
                       unsigned char *after) {
    int any = 0;
    unsigned char level = before;
    for (unsigned i = 0; r && i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        if (ch == OTHR_BOOST) {
            if (e->kind == PSTK_STATE && e->id == OTHR_ID_BOOST) {
                const unsigned char on = e->value != 0;
                if (toggle) {
                    if (on) {
                        level = !level;
                        any = 1;
                    }
                } else {
                    level = on;
                    any = 1;
                }
            } else if (e->kind == PSTK_ACTION && e->id == OTHR_ID_STOP) {
                level = 0;
                any = 1;
            }
        } else if (e->kind == PSTK_ACTION && e->id == OTHR_ID_TRAVEL) {
            level = !level;
            any = 1;
        }
    }
    *after = level;
    return any;
}
/* The shown level of a channel at T (the HUD's call); the simulation's when no intent stands. */
static unsigned char othr_channel(unsigned ch, unsigned slot, uint64_t T, unsigned char sim, int toggle,
                                  int *intent) {
    *intent = 0;
    if (othr_refused_at[ch] &&
        (sim != othr_refused_state[ch] || T > othr_refused_at[ch] + OTHR_REFUSE_HOLD)) {
        othr_refused_at[ch] = 0;
    }
    const uint64_t first = T > othr_grace ? T - othr_grace + 1 : 1;
    unsigned char shown = sim, prev = sim;
    int open = 0, primed = 0;
    for (uint64_t t = first; t <= T + pilot_delay; t++) {
        pstk_record r;
        unsigned char after;
        if (!othr_record(slot, t, T, &r) || !othr_intent(ch, &r, toggle, prev, &after)) {
            continue;
        }
        if (!primed) { /* the level before the window's first intent: the simulation's then (or now, for a pending one) */
            unsigned char then = sim;
            if (t <= T && t > 1) {
                othr_level_at(ch, t - 1, &then);
            }
            prev = then;
            primed = 1;
            othr_intent(ch, &r, toggle, prev, &after);
        }
        if (after == prev) {
            continue;
        }
        if (after && othr_refused_at[ch]) {
            continue; /* after a refusal no switch-on of its own */
        }
        if (t <= T) {
            /* Applied: confirmed once the simulation showed it at a tick since, refused after the grace
             * without. */
            int seen = 0;
            unsigned asked = 0;
            for (uint64_t u = t; u <= T; u++) {
                const othr_level *l = &othr_levels[ch][u % OTHR_RING];
                if (l->valid && l->tick == u) {
                    ++asked;
                    if (l->state == after) {
                        seen = 1;
                        break;
                    }
                }
            }
            if (seen) {
                prev = after;
                open = 0;
                shown = sim;
                continue;
            }
            if (T - t + 1 >= othr_grace) {
                if (othr_refused_at[ch] == T) {
                    continue; /* the HUD asked twice this tick */
                }
                if (asked * 2 >= othr_grace) {
                    ++othr_refused[ch];
                    othr_refused_at[ch] = T;
                    othr_refused_state[ch] = sim;
                } else {
                    ++othr_unseen[ch];
                }
                continue; /* the level stays what it was */
            }
        }
        prev = after;
        shown = after;
        open = 1;
    }
    *intent = open;
    return open ? shown : sim;
}
/* Confirmations, once per tick: how long the simulation took to show an applied intent (the grace follows
 * it). */
static void othr_confirm(unsigned ch, unsigned slot, uint64_t T) {
    unsigned char now, before;
    if (!othr_level_at(ch, T, &now) || !othr_level_at(ch, T - 1, &before) || now == before) {
        return;
    }
    for (unsigned back = 0; back < OTHR_GRACE_MAX && back < T; back++) {
        pstk_record r;
        unsigned char after;
        if (!opred_record_applied(slot, T - back, &r) ||
            !othr_intent(ch, &r, ch == OTHR_BOOST && othr_toggle(), before, &after) || after != now) {
            continue;
        }
        ++othr_confirmed[ch];
        if (back > othr_lag_max) {
            othr_lag_max = back;
        }
        unsigned g = othr_lag_max + 2;
        othr_grace = g < OTHR_GRACE_MIN ? OTHR_GRACE_MIN : g > OTHR_GRACE_MAX ? OTHR_GRACE_MAX : g;
        return;
    }
}
