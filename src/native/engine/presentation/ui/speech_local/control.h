/* Speech local, part: arming, the step's frame, the stop and the status row (the line hooks' install is in
 * c_kept.h). */

/* ---- Arming, the step's frame, stop, status ---- */

/* gate.speech_local(): before the first tick, after the speak timer (an identical rerun after a UI reload
 * answers 1). */
static int spl_arm(void) {
    if (spl_armed) {
        return stats.active != 0;
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread || !speak_timer_installed ||
        !speak_timer_patched) {
        spl_stage = "refused";
        return 0;
    }
    if (speak_mute_site() != SPEAK_MUTE_ORIGINAL) {
        spl_stage = "site";
        return 0;
    }
    spl_frames = spl_toggles = spl_catchup = spl_far = spl_near = spl_unknown = spl_flips = 0;
    spl_muted = spl_site_muted = spl_lazy = 0;
    spl_armed = 1;
    spl_stage = "armed";
    spl_owner_depth = 0;
    spl_owner_before = 0;
    spl_owner_frames = spl_owner_played = spl_owner_muted = 0;
    spl_lines_tried = 0;
    spl_speaker_next = 0;
    memset(spl_speakers, 0, sizeof(spl_speakers));
    spl_cues_noted = spl_cues_cleared = spl_convs_noted = spl_voices_noted = 0;
    spl_readout_asked = spl_readout_off_count = 0;
    return 1;
}
/* gate.speech_local_frame(): once per step, in the probe's frame. Answers the state (1 muted). */
static int spl_frame(void) {
    if (!spl_armed || !stats.active) {
        return 0;
    }
    ++spl_frames;
    spl_lines_install(); /* once, when the slots' near page is there */
    if (spl_lines_installed) {
        spl_dur_scan(*(unsigned char **)(X4P(SPL_PICK_BEGIN)), X4P(SPL_PICK_END)); /* rows only */
    }
    const int want = spl_want();
    if (want >= 0) {
        if (spl_owner_depth) {
            spl_owner_before =
                    want; /* never inside an owned frame in the probe's frame; kept right if it were */
        } else {
            (void)spl_set(want);
        }
    }
    if (spl_lazy && !spl_owner_depth) {
        (void)spl_site(spl_muted); /* the step's answer on the site between the steps */
    }
    return spl_muted;
}
/* Stop: the site back before the speak timer's own restore. A foreign value stays. */
static void spl_restore(void) {
    spl_lines_restore();
    if (!spl_armed) {
        return;
    }
    if (spl_site_muted && speak_site_swap(SPEAK_MUTE_SITE, SPEAK_MUTE_PATCHED, SPEAK_MUTE_ORIGINAL)) {
        spl_site_muted = 0;
    }
    if (!spl_site_muted) {
        spl_muted = 0;
    }
    spl_lazy = 0;
    spl_armed = 0;
    spl_owner_depth = 0;
    spl_stage = "restored";
}
/* spl_status's fields armed= to subtitles= */
static void spl_status_armed(status_row *row) {
    status_int(row, "armed", spl_armed);
    status_int(row, "muted", spl_muted);
    status_hex_digits(row, "site", speak_mute_site(), 4);
    status_u64(row, "frames", spl_frames);
    status_u64(row, "toggles", spl_toggles);
    status_u64(row, "catchup", spl_catchup);
    status_u64(row, "far", spl_far);
    status_u64(row, "near", spl_near);
    status_u64(row, "unknown", spl_unknown);
    status_text(row, "stage", spl_stage);
    status_key(row, "owned");
    status_append_u64(row, spl_owner_frames);
    status_append_text(row, "/");
    status_append_u64(row, spl_owner_played);
    status_append_text(row, "/");
    status_append_u64(row, spl_owner_muted);
    status_key(row, "lines");
    status_append_int(row, spl_lines_installed);
    status_append_text(row, "/");
    status_append_i64(row, spl_lines_noted);
    status_append_text(row, "/");
    status_append_i64(row, spl_lines_played);
    status_append_text(row, "/");
    status_append_i64(row, spl_lines_muted);
    status_key(row, "cues");
    status_append_int(row, spl_queue_installed);
    status_append_text(row, "/");
    status_append_i64(row, spl_cues_noted);
    status_append_text(row, "/");
    status_append_i64(row, spl_cues_cleared);
    status_key(row, "subtitles");
    status_append_int(row, spl_pick_installed);
    status_append_text(row, "/");
    status_append_i64(row, spl_pick_hidden);
}
static int spl_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    spl_status_armed(&row);
    status_key(&row, "cut");
    status_append_int(&row, spl_cut_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_cut_calls);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_cut_ended);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_cut_none);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_cut_plain);
    status_key(&row, "finish");
    status_append_int(&row, spl_finish_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_finish_calls);
    status_i64(&row, "durs", spl_dur_changes);
    status_key(&row, "first");
    status_append_int(&row, spl_first_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_first_same_n);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_first_other);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_first_plain);
    status_int(&row, "lazy", spl_lazy);
    status_int(&row, "site_muted", spl_site_muted);
    status_u64(&row, "flips", spl_flips);
    status_i64(&row, "convs", spl_convs_noted);
    status_int(&row, "readout", !spl_readout_off);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_readout_asked);
    status_append_text(&row, "/");
    status_append_i64(&row, spl_readout_off_count);
    status_i64(&row, "voices", spl_voices_noted);
    return status_end(&row);
}
