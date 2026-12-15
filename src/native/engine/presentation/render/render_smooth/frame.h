/* Right before X4's slot 10 (MoveWorker; pres_render_call): what this call draws against what the previous
 * one drew. */
static void rsm_frame(void) {
    if (!rsm_armed || !stats.active || !rsm_valid) {
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const int extra = InterlockedCompareExchange(&rf_frame_open, 0, 0) != 0,
              mid = InterlockedCompareExchange(&rmid_open, 0, 0) != 0;
    const double d = (double)stats.issued + (rf_fps ? rdisp_s_time : 0.0);
    ++rsm_seq;
    ++rsm_frames[mid ? 2 : extra ? 1 : 0];
    ++rsm_frame_calls;
    int valid = rsm_have_last && (t0.QuadPart - rsm_last_qpc) * 1000 <= (int64_t)RSM_GAP_MS * rf_freq();
    const double a = valid ? d - rsm_last_d : 0.0;
    if (valid && (a < -0.5 || a > 4.0)) {
        valid = 0;
    }
    rsm_have_last = 1;
    rsm_last_d = d;
    rsm_last_qpc = t0.QuadPart;
    const int stall = valid && a < 0.02;
    if (valid) {
        ++rsm_measured;
        rsm_adv_sum += a;
        if (stall) {
            ++rsm_clock_stalls;
        }
    }
    unsigned bank = 2;
    if (!sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank != rsm_bank) {
        ++rsm_bank_changed;
        rsm_have_last = 0;
        return;
    }
    const int count_it = valid && !stall;
    unsigned measured[RSM_CATS] = {0}, still_any[RSM_CATS] = {0};
    /* the camera in its zone */
    {
        unsigned char *camera, *table, *entries, *anchor, *key = NULL;
        uint64_t count = 0;
        float f[16];
        if (rsm_cam.valid && rdisp_table(bank, &camera, &table, &entries, &count, &anchor) &&
            camera == rsm_cam.camera && rsm_cam.zi < count &&
            sample_read(entries + rsm_cam.zi * RDISP_ENTRY, &key, 8) && key == rsm_cam.zone &&
            sample_read(entries + rsm_cam.zi * RDISP_ENTRY + RDISP_ENTRY_POSE, f, 64) && rdisp_finite(f)) {
            if (count_it && rsm_cam.drawn_valid && rsm_cam.drawn_seq + 1 == rsm_seq) {
                rdisp_xf p, q;
                rdisp_xf_from(rsm_cam.drawn, &p);
                rdisp_xf_from(f, &q);
                if (rsm_cam.moving) {
                    double dt[3] = {q.t[0] - p.t[0], q.t[1] - p.t[1], q.t[2] - p.t[2]};
                    const double m = rdisp_norm3(dt);
                    const double along =
                            (dt[0] * rsm_cam.dp[0] + dt[1] * rsm_cam.dp[1] + dt[2] * rsm_cam.dp[2]) /
                            (rsm_cam.step_m * rsm_cam.step_m);
                    const int still =
                            f[0] == rsm_cam.drawn[0] && f[1] == rsm_cam.drawn[1] && f[2] == rsm_cam.drawn[2];
                    rsm_note(&rsm_cats[RSM_CAMT], m / rsm_cam.step_m, along, a, still, m, 0);
                    ++measured[RSM_CAMT];
                    still_any[RSM_CAMT] |= (unsigned)still;
                }
                if (rsm_cam.turning) {
                    const double angle = predict_angle(q.r, p.r);
                    const int still = !memcmp(f + 4, rsm_cam.drawn + 4, 48);
                    rsm_note(&rsm_cats[RSM_CAMR], angle / rsm_cam.step_rad, angle / rsm_cam.step_rad, a,
                             still, 0, angle * 1000.0);
                    ++measured[RSM_CAMR];
                    still_any[RSM_CAMR] |= (unsigned)still;
                }
            }
            memcpy(rsm_cam.drawn, f, 64);
            rsm_cam.drawn_valid = 1;
            rsm_cam.drawn_seq = rsm_seq;
        } else {
            rsm_cam.drawn_valid = 0;
        }
    }
    /* the followed objects */
    rsm_obj *objs = rsm_objs[rsm_gen];
    const unsigned n = rsm_count[rsm_gen];
    for (unsigned i = 0; i < n; i++) {
        rsm_obj *o = &objs[i];
        if (!o->tracked) {
            continue;
        }
        unsigned char *block = NULL;
        float f[16];
        if (!sample_read(rdisp_vc(o->object, bank) + RDISP_VC_BLOCK, &block, 8) || !block ||
            !sample_read(block, f, 64) || !rdisp_finite(f)) {
            o->drawn_valid = 0;
            continue;
        }
        if (count_it && o->drawn_valid && o->drawn_seq + 1 == rsm_seq) {
            const int still = !memcmp(f, o->drawn, 64);
            rsm_cat *c = &rsm_cats[o->cat];
            if (o->moving) {
                double dt[3] = {(double)f[0] - (double)o->drawn[0], (double)f[1] - (double)o->drawn[1],
                                (double)f[2] - (double)o->drawn[2]};
                const double m = rdisp_norm3(dt);
                const double along =
                        (dt[0] * o->dp[0] + dt[1] * o->dp[1] + dt[2] * o->dp[2]) / (o->step_m * o->step_m);
                rsm_note(c, m / o->step_m, along, a, still, m, o->dist > 1.0 ? m / o->dist * 1000.0 : 0.0);
            } else {
                rdisp_xf p, q;
                rdisp_xf_from(o->drawn, &p);
                rdisp_xf_from(f, &q);
                const double angle = predict_angle(q.r, p.r);
                rsm_note(c, angle / o->step_rad, angle / o->step_rad, a, still, 0, 0);
            }
            ++measured[o->cat];
            still_any[o->cat] |= (unsigned)still;
        }
        memcpy(o->drawn, f, 64);
        o->drawn_valid = 1;
        o->drawn_seq = rsm_seq;
    }
    for (unsigned c = 0; c < RSM_CATS; c++) {
        if (measured[c]) {
            ++rsm_cats[c].frames;
            if (still_any[c]) {
                ++rsm_cats[c].still_frames;
            }
        }
    }
    QueryPerformanceCounter(&t1);
    rsm_frame_us = rf_us(t1.QuadPart - t0.QuadPart);
    rsm_frame_us_sum += rsm_frame_us;
    if (rsm_frame_us > rsm_frame_us_max) {
        rsm_frame_us_max = rsm_frame_us;
    }
}
