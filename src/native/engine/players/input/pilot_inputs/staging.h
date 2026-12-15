/* Pilot inputs, part: records staged from the wire, chosen for this tick, and the own ones pending. */

/* ---- Records from the wire ---- */

/* Staging from the wire: the record's own capture tick plus the agreed delay
 * gives its single apply tick, which must still be ahead of every pass. */
#ifndef X4MP_RUST_PILOT_INPUTS /* only this module's C reads it before core/net/adaptive.h */
static int adapt_replay; /* core/net/adaptive.h: a journal replay (test only) */
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: records_latch.rs and records_apply.rs */
static int pilot_stage_record(unsigned slot, const unsigned char bytes[PILOT_RECORD_BYTES], uint64_t now) {
    pilot_record r;
    if (!pilot_armed || pilot_source != PILOT_SOURCE_WIRE || slot < 1 || slot > pilot_slot_count ||
        (pilot_stock_slots >> (slot - 1) & 1u) || !pilot_decode(bytes, &r)) {
        return 0;
    }
    uint64_t back = (uint16_t)(now - r.capture16);
    if (back > now) {
        return 0;
    }
    uint64_t capture = now - back, apply = capture + pilot_delay;
    if (!capture || apply <= now || apply >= now + PILOT_RING) {
        InterlockedIncrement64(&pilot_late);
        pilot_stage = "late_record";
        return 0;
    }
    /* A stand-in row carries none. */
    if (!pilot_slot_present(slot, capture)) {
        pilot_stage = "absent_record";
        return 0;
    }
    /* The own record must come back as it was proposed. */
    if (slot == stats.slot) {
        for (unsigned i = 0; i < PILOT_LOCAL_RING; i++) {
            pilot_local *l = &pilot_locals[i];
            if (!adapt_replay && l->used && l->capture == capture &&
                memcmp(l->bytes, bytes, PILOT_RECORD_BYTES)) {
                pilot_stage = "echo_mismatch";
                return 0;
            }
        }
    }
    pilot_staged *e = &pilot_ring[apply % PILOT_RING];
    unsigned bit = 1u << (slot - 1);
    if (e->tick != apply) {
        if (e->present && e->tick > now) {
            pilot_stage = "ring_conflict";
            return 0;
        }
        memset(e, 0, sizeof(*e));
        e->tick = apply;
    }
    if (e->present & bit) {
        return !memcmp(e->bytes[slot - 1], bytes, PILOT_RECORD_BYTES);
    }
    memcpy(e->bytes[slot - 1], bytes, PILOT_RECORD_BYTES);
    e->present |= bit;
    InterlockedIncrement64(&pilot_staged_count);
    return 1;
}

/* ---- This tick's records ---- */

/* Every slot's record for this tick, from the ring or the test plan; a slot drives when it has a solver. */
static int pilot_frame_records(uint64_t tick) {
    int window = tick >= pilot_start && tick <= pilot_stop;
    pilot_staged *e = &pilot_ring[tick % PILOT_RING];
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        pilot_slot *s = &pilot_slots[i];
        pilot_record r;
        s->driving = 0;
        if (!window || (pilot_stock_slots >> i & 1u)) {
            continue;
        }
        /* Absent (hot join): no record before its handover; its ship stays as the identity plan left it. */
        if (pilot_slot_silent(i + 1, tick, pilot_delay)) {
            InterlockedIncrement64(tick >= pilot_delay && pilot_slot_dropped(i + 1, tick - pilot_delay)
                                           ? &pilot_drop_skips
                                           : &pilot_absent_skips);
            continue;
        }
        if (pilot_source == PILOT_SOURCE_SCRIPT) {
            pilot_script(i + 1, tick, pilot_start, &r);
        } else {
            if (e->tick != tick || !(e->present & (1u << i))) {
                InterlockedIncrement64(&pilot_missing);
                pilot_stage = "missing_record";
                return 0;
            }
            if (!pilot_decode(e->bytes[i], &r) || r.capture16 != (uint16_t)(tick - pilot_delay)) {
                pilot_stage = "delay_mismatch";
                return 0;
            }
        }
        s->record = r;
        if (!s->resolved) {
            InterlockedIncrement64(&pilot_unresolved);
        } else if (!s->solver) {
            InterlockedIncrement64(&pilot_no_solver);
        } else {
            s->driving = 1;
        }
    }
    return 1;
}

/* ---- Own records not applied yet ---- */

/* How many own records wait for their apply tick; the applied ones are freed. */
static unsigned pilot_locals_pending(uint64_t tick) {
    unsigned n = 0;
    for (unsigned i = 0; i < PILOT_LOCAL_RING; i++) {
        pilot_local *l = &pilot_locals[i];
        if (l->used && l->apply <= tick) {
            l->used = 0;
        }
        n += l->used;
    }
    return n;
}
#endif
