/* Own predict, part: the held controls folded from a slot's stock records, and the records a slot applies
 * or will apply (pilot_stock's records and rings). Kept C while pilot_stock's record has no Rust mirror;
 * included by command.h at this spot (C) and by c_kept.h (Rust). */

/* One record's events in order: ranges and states are held, the wheel (range 0xa) is an impulse of
 * its own tick, actions and SPACE edges are counted (not modelled). A record without the cursor
 * flag has zero cursor outputs (d95180 then reads zero). */
static void opred_fold(opred_held *h, const pstk_record *r, uint64_t *actions, uint64_t *edges) {
    int wheel = opred_index(pstk_replay_ranges, OPRED_RANGES, 0xa);
    if (wheel >= 0) {
        h->range[wheel] = 0.0f;
    }
    for (unsigned i = 0; i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        int at;
        if (e->kind == PSTK_RANGE && (at = opred_index(pstk_replay_ranges, OPRED_RANGES, e->id)) >= 0) {
            float f;
            memcpy(&f, &e->value, 4);
            if (isfinite(f)) {
                h->range[at] = f;
            }
        } else if (e->kind == PSTK_STATE &&
                   (at = opred_index(pstk_replay_states, OPRED_STATES, e->id)) >= 0) {
            h->state[at] = e->value ? 1 : 0;
        } else if (e->kind == PSTK_ACTION) {
            if (actions) {
                ++*actions;
            }
        } else if (e->kind == PSTK_SPACE) {
            if (edges) {
                ++*edges;
            }
        }
    }
    for (unsigned i = 0; i < OPRED_CURSOR; i++) {
        h->cursor[i] = (r->flags & PSTK_FLAG_CURSOR) && isfinite(r->cursor[i]) ? r->cursor[i] : 0.0f;
    }
}
static void opred_features(const opred_held *h, double phi[OPRED_FEATURES]) {
    for (unsigned i = 0; i < OPRED_CURSOR; i++) {
        phi[i] = h->cursor[i];
    }
    for (unsigned i = 0; i < OPRED_RANGES; i++) {
        phi[OPRED_CURSOR + i] = h->range[i];
    }
    for (unsigned i = 0; i < OPRED_STATES; i++) {
        phi[OPRED_CURSOR + OPRED_RANGES + i] = h->state[i];
    }
}
/* The record a slot applies at tick t, from the staging ring (consumed entries keep their bytes). */
static int opred_record_applied(unsigned slot, uint64_t t, pstk_record *r) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const pstk_staged *e = &pstk_ring[slot - 1][t % PSTK_RING];
    return e->tick == t && e->length && pstk_decode(e->bytes, e->length, r);
}
/* A record that applies at t > now: the own slot's from this client's capture ring, another slot's
 * once it has arrived (staged and not yet consumed). */
static int opred_record_pending(unsigned slot, int own, uint64_t t, pstk_record *r) {
    if (own) {
        if (pilot_delay_of) { /* the delay follows the step rate: the capture whose record applies at t, if any */
            for (uint64_t c = t > 1 ? t - 1 : 0; c && t - c <= OPRED_HORIZON_MAX + 2u; c--) {
                const pstk_local *l = &pstk_locals[c % PSTK_RING];
                if (l->used && l->capture == c && l->apply == t) {
                    return pstk_decode(l->bytes, l->length, r);
                }
            }
            return 0;
        }
        if (t < pilot_delay) {
            return 0;
        }
        const pstk_local *l = &pstk_locals[(t - pilot_delay) % PSTK_RING];
        return l->used && l->capture == t - pilot_delay && l->apply == t &&
               pstk_decode(l->bytes, l->length, r);
    }
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const pstk_staged *e = &pstk_ring[slot - 1][t % PSTK_RING];
    return e->present && e->tick == t && pstk_decode(e->bytes, e->length, r);
}
