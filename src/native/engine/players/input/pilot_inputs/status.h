/* Pilot inputs, part: the stop reason of a pilot failure, and the status rows. */

/* ---- The stop reason ---- */

/* The stop code of a pilot failure: that of the module that failed (pilot_native 113, pilot_stock 155, and
 * the slot modules built on them), 91 for every other. */
static unsigned pilot_stop_reason(void) {
    return pnat_failed ? (pnat_mode == PNAT_MODE_STOCK ? (uirep_failed    ? 164u
                                                          : pchair_failed ? 226u
                                                          : phelm_failed  ? 225u
                                                          : ptele_failed  ? 222u
                                                          : pfoot_failed  ? PFOOT_STOP_REASON
                                                          : pres_failed   ? 162u
                                                          : pslot_failed  ? 161u
                                                          : pdeath_failed ? 163u
                                                                          : PSTK_STOP_REASON)
                                                       : PNAT_STOP_REASON)
                       : 91u;
}

/* ---- Status rows ---- */

/* gate.pilot_pending: frame_tick= and the own records not applied yet. */
static int pilot_pending(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "frame_tick=%llu", (unsigned long long)pilot_frame_tick);
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < PILOT_LOCAL_RING; i++) {
        pilot_local *l = &pilot_locals[i];
        char hex[2 * PILOT_RECORD_BYTES + 1];
        if (!l->used || l->apply <= pilot_frame_tick) {
            continue;
        }
        pilot_hex(l->bytes, PILOT_RECORD_BYTES, hex);
        n += snprintf(out + n, capacity - (size_t)n, " %llu:%llu:%s", (unsigned long long)l->capture,
                      (unsigned long long)l->apply, hex);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* gate.pilot_inputs_frame: this step's receipt, PILOT_1:tick:applied:receipt. */
static int pilot_frame_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "PILOT_1:%llu:%lld:%016llx", (unsigned long long)pilot_frame_tick,
                     (long long)InterlockedCompareExchange64(&pilot_frame_applied, 0, 0),
                     (unsigned long long)InterlockedCompareExchange64(&pilot_frame_receipt, 0, 0));
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* gate.pilot_inputs_status: the module's keys, a part per slot, then the absent, join, dropped, device and
 * native parts. Tools parse the keys in order. */
static int pilot_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "armed=%d installed=%d live=%ld source=%s delay=%u window=%llu-%llu slots=%u frames=%llu "
            "frame_tick=%llu frame_applied=%lld frame_receipt=%016llx applied=%lld receipt=%016llx calls=%lld missing=%lld late=%lld "
            "unresolved=%lld no_solver=%lld bad_limits=%lld forced=%lld staged=%lld captures=%lld local_pending=%u suppress=%u "
            "controls_owned=%d park=%u/%u/%u/%u/%u retakes=%lld refreshes=%lld ui_passes=%lld neutral=%lld "
            "open=%lld restore_open=%lld restored=%d stage=%s failures=%lld",
            pilot_armed, pilot_installed, pilot_live,
            pilot_source == PILOT_SOURCE_WIRE     ? "wire"
            : pilot_source == PILOT_SOURCE_SCRIPT ? "script"
                                                  : "none",
            pilot_delay, (unsigned long long)pilot_start, (unsigned long long)pilot_stop, pilot_slot_count,
            (unsigned long long)pilot_frames, (unsigned long long)pilot_frame_tick,
            (long long)pilot_frame_applied, (unsigned long long)pilot_frame_receipt, (long long)pilot_applied,
            (unsigned long long)pilot_receipt, (long long)pilot_calls, (long long)pilot_missing,
            (long long)pilot_late, (long long)pilot_unresolved, (long long)pilot_no_solver,
            (long long)pilot_bad_limits, (long long)pilot_forced, (long long)pilot_staged_count,
            (long long)pilot_captures, pilot_locals_pending(pilot_frame_tick), pilot_suppress,
            pilot_controls_owned, pilot_controls_base, pilot_controls_seen, pilot_controls_contexts,
            pilot_controls_flight, pilot_controls_authority, (long long)pilot_controls_retakes,
            (long long)pilot_controls_refreshes, (long long)pilot_controls_ui_passes,
            (long long)pilot_neutral, (long long)pilot_open, (long long)pilot_restore_open, pilot_restored,
            pilot_stage, (long long)pilot_failures);
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < pilot_slot_count; i++) {
        pilot_slot *s = &pilot_slots[i];
        n += snprintf(out + n, capacity - (size_t)n, " s%u=%016llx/%u/%u/%u/%lld/%lld", i + 1,
                      (unsigned long long)s->saved, s->resolved, s->driving, s->player,
                      (long long)s->applied[0], (long long)s->applied[1]);
    }
    if (n > 0 && (size_t)n < capacity && pilot_absent) {
        int more = pilot_absent_text(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity && pjoin_controls[0]) {
        n += snprintf(out + n, capacity - (size_t)n, " join_controls=%s", pjoin_controls);
    }
    if (n > 0 && (size_t)n < capacity && pjoin_in_window_diag) {
        n += snprintf(out + n, capacity - (size_t)n, " join_resume=%d", pjoin_resume_done);
    }
    if (n > 0 && (size_t)n < capacity && pilot_dropped) {
        n += snprintf(out + n, capacity - (size_t)n, " dropped=%x drop_skips=%lld", pilot_dropped,
                      (long long)pilot_drop_skips);
        for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < PILOT_SLOTS; i++) {
            if (pilot_dropped >> i & 1u) {
                n += snprintf(out + n, capacity - (size_t)n, " drop%u=%llu", i + 1,
                              (unsigned long long)pilot_drop_from[i]);
            }
        }
    }
    if (n > 0 && (size_t)n < capacity && pilot_device_armed) {
        int more = pilot_device_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity && pnat_armed) {
        int more = pnat_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
