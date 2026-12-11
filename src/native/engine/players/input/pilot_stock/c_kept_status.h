/* Pilot stock, part: the status row (the receipt's PSTOCK_1 part: frame_text.h). */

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
