/* ---- Arming and rows ---- */

/* gate.render_smooth(on): a measurement, armed at any time. */
static int rsm_arm(int on) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (on && !rsm_armed) {
        rsm_reset();
        memset(rsm_cats, 0, sizeof(rsm_cats));
    }
    rsm_armed = on;
    return 1;
}
/* Part 0: the frames, samples, objects, zones and times of the whole run. */
static void rsm_status_totals(status_row *row) {
    status_int(row, "armed", rsm_armed);
    status_int(row, "valid", rsm_valid);
    status_key(row, "frames");
    status_append_u64(row, rsm_frames[0]);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frames[1]);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frames[2]);
    status_u64(row, "measured", rsm_measured);
    status_u64(row, "clock_stalls", rsm_clock_stalls);
    status_fixed(row, "adv_sum_x1000", rsm_adv_sum * 1000.0, 0);
    status_u64(row, "samples", rsm_samples);
    status_u64(row, "sample_fail", rsm_sample_fail);
    status_u64(row, "no_zone", rsm_no_zone);
    status_uint(row, "objs", rsm_count[rsm_gen]);
    status_uint(row, "objs_max", rsm_objs_max);
    status_key(row, "tracked");
    status_append_uint(row, rsm_tracked[RSM_ZONE]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_FAR]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_NEAR]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_SHOT]);
    status_u64(row, "capped", rsm_capped);
    status_u64(row, "reparented", rsm_reparented);
    status_u64(row, "bank_changed", rsm_bank_changed);
    status_key(row, "zones");
    status_append_u64(row, rsm_zones_seen);
    status_append_text(row, "/");
    status_append_u64(row, rsm_zones_far);
    status_key(row, "sample_us");
    status_append_u64(row, rsm_sample_us);
    status_append_text(row, "/");
    status_append_u64(row, rsm_samples ? rsm_sample_us_sum / rsm_samples : 0);
    status_append_text(row, "/");
    status_append_u64(row, rsm_sample_us_max);
    status_key(row, "frame_us");
    status_append_u64(row, rsm_frame_us);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frame_calls ? rsm_frame_us_sum / rsm_frame_calls : 0);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frame_us_max);
    status_u64(row, "shots_out", rsm_shots_out);
}
/* Part 0: the counters since the arm. Part 1..RSM_CATS: one category's counters since the arm, its maxima
 * since the previous call of that part, and its share histogram. */
static int rsm_status(char *out, size_t capacity, unsigned part) {
    if (part > RSM_CATS) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    if (!part) {
        rsm_status_totals(&row);
        return status_end(&row);
    }
    rsm_cat *k = &rsm_cats[part - 1];
    status_text(&row, "cat", rsm_names[part - 1]);
    status_key(&row, "n");
    status_append_u64(&row, k->frames);
    status_append_text(&row, "/");
    status_append_u64(&row, k->still_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, k->n);
    status_append_text(&row, "/");
    status_append_u64(&row, k->still);
    status_append_text(&row, "/");
    status_append_u64(&row, k->back);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->err2 * 1e6, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->share_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->m_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->mrad_max * 1000.0, 0);
    status_key(&row, "hist");
    if (!status_fits(&row)) {
        return 0;
    }
    for (unsigned b = 0; b <= RSM_BINS; b++) {
        if (b) {
            status_append_text(&row, ",");
        }
        status_append_u64(&row, k->hist[b]);
        if (!status_fits(&row)) {
            return 0;
        }
    }
    k->share_max = k->m_max = k->mrad_max = 0;
    return status_length(&row);
}
