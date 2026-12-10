/* Pilot stock, part: the receipt's PSTOCK_1 part and the status row. */

/* ---- The receipt part ---- */

/* determinism/attention/hybrid.h: an owner's ship belongs to its sector's state */
static int hyb_slot_private(unsigned slot);
/* The declared-state receipt of this tick: PSTOCK_1:tick:events:hash:flight:settings, then
 * |S<k>:events:hash:flight per stock slot 2..N ('h' for the flight of a slot whose ship is its sector's,
 * native_gate_hybrid), then the other modules' parts. Never reorder: the receipt is compared byte for
 * byte. */
/* every slot with every part armed: about 400 bytes with eight slots */
#define PSTK_FRAME_TEXT 1024u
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

/* ---- The status row: stock= ... held=, then the other pilot modules' fields ---- */

static int pdeath_status(char *out, size_t capacity); /* players/slots/pilot_death.h */
static int pslot_armed;
static int pslot_status(char *out, size_t capacity); /* players/slots/pilot_slots.h */
#ifndef X4MP_RUST_PILOT_PRESENT
static int pres_armed;
#else /* the Rust state as players/slots/pilot_present/rust.h declares it, needed before it */
int *x4pres_state_pres_armed(void);
#define pres_armed (*x4pres_state_pres_armed())
#endif
static int pres_status(char *out, size_t capacity); /* players/slots/pilot_present.h */
#ifndef X4MP_RUST_PILOT_FOOT_BODY
static int pfbody_armed;
#else /* the Rust state as players/on_foot/pilot_foot_body/rust.h declares it, needed before it */
int *x4pfbody_state_pfbody_armed(void);
#define pfbody_armed (*x4pfbody_state_pfbody_armed())
#endif
static int pfbody_status(char *out, size_t capacity); /* players/on_foot/pilot_foot_body.h */
#ifndef X4MP_RUST_PILOT_TELEPORT
static int ptele_armed;
#else /* the Rust state as players/slots/pilot_teleport/rust.h declares it, needed before it */
int *x4ptele_state_ptele_armed(void);
#define ptele_armed (*x4ptele_state_ptele_armed())
#endif
static int ptele_status(char *out, size_t capacity); /* players/slots/pilot_teleport.h */
static int pstk_status(char *out, size_t capacity) {
    char keys[PSTK_LOCAL_KEYS * 32 + 2];
    pstk_local_keys_text(keys, sizeof(keys));
    int n = snprintf(
            out, capacity,
            " stock=%s slot=%u slots=%x flight=%u/%u capture_start=%llu first_apply=%llu recorded=%lld dropped=%lld "
            "replayed=%lld records=%lld staged=%lld space=%lld/%lld cursor=%lld injected=%lld unfocused=%lld overflows=%lld max_events=%lld settings=%016llx "
            "aim=%d/%lld/%lld/%lld/%lld/%lld/%lld local_keys=%s local_ranges=%lld local_pressed=%lld releases=%lld/%lld "
            "unfocused_drops=%lld/%lld/%lld menu_hold=%d/%lld/%lld axis=%lld/%lld/%lld held=%lld",
            pstk_capturing ? "capture" : "replay", pstk_capturing ? pstk_capture_slot : pstk_slot,
            pstk_slot_mask, pstk_flight, pstk_flight_known, (unsigned long long)pstk_capture_start,
            (unsigned long long)pstk_first_apply, (long long)pstk_recorded, (long long)pstk_dropped,
            (long long)pstk_replayed, (long long)pstk_records, (long long)pstk_staged_count,
            (long long)pstk_space_local, (long long)pstk_space_replayed, (long long)pstk_cursor_calls,
            (long long)pstk_injected, (long long)pstk_unfocused, (long long)pstk_overflows,
            (long long)pstk_max_events, (unsigned long long)pstk_settings, pstk_aim_installed,
            (long long)pstk_aim_calls, (long long)pstk_aim_replaced, (long long)pstk_aim_neutral,
            (long long)pstk_aim_samples, (long long)pstk_aim_sample_failures, (long long)pstk_aim_foreign,
            keys, (long long)pstk_local_ranges, (long long)pstk_local_pressed, (long long)pstk_releases,
            (long long)pstk_released_events, (long long)pstk_cursor_unfocused, (long long)pstk_aim_unfocused,
            (long long)pstk_local_unfocused, pstk_menu_hold_on, (long long)pstk_menu_holds,
            (long long)pstk_menu_hold_ends, (long long)pstk_axis_recorded, (long long)pstk_axis_zeroed,
            (long long)pstk_cursor_own, (long long)pstk_held_back);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    int more = pview_status(out + n, capacity - (size_t)n);
    if (!more) {
        return 0;
    }
    n += more;
    if (pslot_armed) {
        more = pslot_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (pres_armed) {
        more = pres_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (pdeath_armed) {
        more = pdeath_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (pfoot_armed) {
        more = pfoot_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (pfbody_armed) {
        more = pfbody_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (pfslot_armed) {
        more = pfslot_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (ptele_armed) {
        more = ptele_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    return n;
}
