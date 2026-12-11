/* Pilot stock, part: the receipt's PSTOCK_1 part (it moves to Rust). */

/* ---- The receipt part ---- */

/* determinism/attention/hybrid.h: an owner's ship belongs to its sector's state */
static int hyb_slot_private(unsigned slot);
/* The declared-state receipt of this tick: PSTOCK_1:tick:events:hash:flight:settings, then
 * |S<k>:events:hash:flight per stock slot 2..N ('h' for the flight of a slot whose ship is its sector's,
 * native_gate_hybrid), then the other modules' parts. Never reorder: the receipt is compared byte for
 * byte. */
static int pstk_frame_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "PSTOCK_1:%llu:%u:%016llx:%u:%016llx",
                     (unsigned long long)pstk_frame_tick, pstk_frame_events,
                     (unsigned long long)pstk_frame_hash, pstk_flight, (unsigned long long)pstk_settings);
    for (unsigned k = 2; n > 0 && (size_t)n < capacity && k <= PILOT_SLOTS; k++) {
        const pstk_slot_frame *f = &pstk_slot_frames[k - 1];
        if (!(pstk_slot_mask >> (k - 1) & 1u)) {
            continue;
        }
        int fresh = f->tick == pstk_frame_tick;
        int more = hyb_slot_private(k)
                           ? snprintf(out + n, capacity - (size_t)n, "|S%u:%u:%016llx:h", k,
                                      fresh ? f->r.count : 0u, (unsigned long long)(fresh ? f->hash : 0))
                           : snprintf(out + n, capacity - (size_t)n, "|S%u:%u:%016llx:%u", k,
                                      fresh ? f->r.count : 0u, (unsigned long long)(fresh ? f->hash : 0),
                                      f->flight);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity && pfoot_armed) { /* slot 1 on foot: its state and walking bank */
        int more = pfoot_frame_text(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    /* slots 2..N on foot: each one's state, walking bank and FPC pose */
    if (n > 0 && (size_t)n < capacity && pfslot_armed) {
        int more = pfslot_frame_text(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity && pdeath_armed) { /* who has no ship: the same tick on every client */
        int more = snprintf(out + n, capacity - (size_t)n, "|D%x", pdeath_dead);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    /* the session's SETA rule and state (session/seta.h): a client with another rule parts at once */
    if (n > 0 && (size_t)n < capacity) {
        int more = seta_frame_text(out + n, capacity - (size_t)n);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
