/* Render shots, part: arming, the gate's checks, the stop and the RENDER_SHOTS row. */

/* ---- Arming, the gate's checks, status ---- */

static int rshot_mode_of(const char *text, size_t length) {
    if (!text) {
        return RSHOT_OFF;
    }
    if (length == 4 && !memcmp(text, "lead", 4)) {
        return RSHOT_LEAD;
    }
    if (length == 6 && !memcmp(text, "motion", 6)) {
        return RSHOT_MOTION;
    }
    if (length == 5 && !memcmp(text, "probe", 5)) {
        return RSHOT_PROBE;
    }
    return RSHOT_OFF;
}
static const char *rshot_mode_name(int mode) {
    return mode == RSHOT_LEAD     ? "lead"
           : mode == RSHOT_MOTION ? "motion"
           : mode == RSHOT_PROBE  ? "probe"
                                  : "off";
}
/* gate.render_shots(mode): after gate.render_motion, before the start; afterwards the same value only. Reads
 * no engine memory: the gate's first tick checks the pins and the Move wrapper and activates it
 * (rshot_check). */
static int rshot_arm(int mode, int started) {
    if (mode != RSHOT_LEAD && mode != RSHOT_MOTION && mode != RSHOT_PROBE) {
        return 0;
    }
    if (started) {
        return rshot_armed && rshot_mode == mode;
    }
    if (!rdisp_motion_mode || rshot_pins_checked < 0) {
        rshot_stage = "refused";
        return 0;
    }
    rshot_mode = mode;
    rshot_armed = 1;
    rshot_pending = 1;
    rshot_restored = 1;
    rshot_stage = "pending";
    rshot_why = "-";
    rshot_failures = 0;
    rshot_reset();
    rshot_note_count = 0;
    InterlockedExchange(&rshot_active, 0);
    return 1;
}
static int rshot_check(void) {
    if (!rshot_armed) {
        return 1;
    }
    if (rshot_pending) {
        rshot_pending = 0;
        if (!image || !rdisp_pins() || !rshot_pins()) {
            return rshot_fail("pins");
        }
        unsigned char *at = NULL;
        if (!(bullet_installed & 2) || !sample_read(X4P(bullet_entries[1]), &at, 8) ||
            at != (unsigned char *)(void *)bullet_move) {
            return rshot_fail("bullet_move");
        }
        rshot_stage = "armed";
        InterlockedExchange(&rshot_active, 1);
    }
    return !InterlockedCompareExchange64(&rshot_failures, 0, 0);
}
static void rshot_restore(void) {
    InterlockedExchange(&rshot_active, 0);
    rshot_pending = 0;
    if (!rshot_armed) {
        return;
    }
    for (unsigned i = 0; i < 200 && rshot_open && GetCurrentThreadId() != rshot_open_thread; i++) {
        Sleep(1);
    }
    rshot_restored = !rshot_open && !rshot_swap_count;
    if (strcmp(rshot_stage, "failed")) {
        rshot_stage = "stopped";
    }
}
/* rshot_status's fields mode= to restored= */
static void rshot_status_mode(status_row *row) {
    status_text(row, "mode", rshot_mode_name(rshot_mode));
    status_int(row, "armed", rshot_armed);
    status_int(row, "active", rshot_active);
    status_text(row, "stage", rshot_stage);
    status_text(row, "why", rshot_why);
    status_u64(row, "noted", rshot_noted);
    status_u64(row, "notes_capped", rshot_notes_capped);
    status_u64(row, "samples", rshot_samples);
    status_u64(row, "sample_skip", rshot_sample_skip);
    status_uint(row, "items", rshot_valid ? rshot_count[rshot_gen] : 0u);
    status_u64(row, "items_max", rshot_items_max);
    status_u64(row, "capped", rshot_capped);
    status_u64(row, "dead", rshot_dead);
    status_u64(row, "not_bullet", rshot_not_bullet);
    status_u64(row, "elsewhere", rshot_elsewhere);
    status_u64(row, "no_block", rshot_no_block);
    status_u64(row, "first", rshot_first);
    status_u64(row, "moved", rshot_moved);
    status_u64(row, "snaps", rshot_snaps);
    status_u64(row, "reparented", rshot_reparented);
    status_u64(row, "frames", rshot_frames);
    status_u64(row, "swapped", rshot_swapped);
    status_u64(row, "restores", rshot_restores);
    status_u64(row, "stale", rshot_stale);
    status_u64(row, "gone", rshot_gone);
    status_u64(row, "clamped", rshot_clamped);
    status_u64(row, "own", rshot_own);
    status_key(row, "lead_m");
    status_append_general(row, rshot_lead_last, 3);
    status_append_text(row, "/");
    status_append_general(row, rshot_lead_max, 3);
    status_general(row, "disp_m", rshot_disp_max, 4);
    status_u64(row, "probe", rshot_probe);
    status_u64(row, "probe_refused", rshot_probe_refused);
    status_u64(row, "full", rshot_full);
    status_u64(row, "foreign", rshot_foreign);
    status_u64(row, "nested", rshot_nested);
    status_i64(row, "failures", rshot_failures);
    status_int(row, "restored", rshot_restored);
}
static int rshot_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    rshot_status_mode(&row);
    status_key(&row, "sample_us");
    status_append_u64(&row, rshot_sample_us);
    status_append_text(&row, "/");
    status_append_u64(&row, rshot_samples ? rshot_sample_us_sum / rshot_samples : 0);
    status_append_text(&row, "/");
    status_append_u64(&row, rshot_sample_us_max);
    status_key(&row, "apply_us");
    status_append_u64(&row, rshot_apply_us);
    status_append_text(&row, "/");
    status_append_u64(&row, rshot_frames ? rshot_apply_us_sum / rshot_frames : 0);
    status_append_text(&row, "/");
    status_append_u64(&row, rshot_apply_us_max);
    status_int(&row, "bend", rshot_bend_rule);
    status_u64(&row, "bent", rshot_bent);
    status_key(&row, "bend_m");
    status_append_general(&row, rshot_bend_last, 3);
    status_append_text(&row, "/");
    status_append_general(&row, rshot_bend_max, 3);
    status_key(&row, "aims");
    status_append_u64(&row, rshot_aimed);
    status_append_text(&row, "/");
    status_append_u64(&row, rshot_aims);
    status_u64(&row, "ahead_from", rshot_ahead_from);
    status_u64(&row, "ahead_to", rshot_ahead_to);
    status_key(&row, "hits");
    status_append_u64(&row, rshot_hits);
    status_append_text(&row, ":");
    status_append_fixed(&row, rshot_hits ? rshot_hit_sum / (double)rshot_hits : 0.0, 2);
    status_append_text(&row, ":");
    status_append_fixed(&row, rshot_hit_max, 1);
    status_append_text(&row, ":");
    status_append_fixed(&row, rshot_hits ? rshot_hit_lead / (double)rshot_hits : 0.0, 1);
    return status_end(&row);
}
