/* Own solver, part: rows and status. */

/* ---- Rows and status ---- */

static void osolv_score(unsigned kind, double p, double a, int exact) {
    osolv_stat *s = &osolv_stats[kind];
    if (!isfinite(p) || !isfinite(a)) {
        return;
    }
    ++s->n;
    s->exact += exact != 0;
    s->sum_p += p;
    s->sum_a += a;
    if (p > s->max_p) {
        s->max_p = p;
    }
    if (a > s->max_a) {
        s->max_a = a;
    }
}
static int osolv_pair(char *out, size_t capacity, const char *name, int have, double p, double a) {
    status_row row = status_continue(out, capacity);
    status_key(&row, name);
    if (have) {
        status_append_general(&row, p, 4);
        status_append_text(&row, "/");
        status_append_general(&row, a, 4);
    } else {
        status_append_text(&row, "-");
    }
    return status_length(&row);
}
/* Boost, travel, travel starting, highway of the own ship's Agent: bits 1 2 4 8; 16 unread. */
static unsigned osolv_drive(const unsigned char *controller) {
    unsigned char *agent = NULL, b[4];
    uint32_t index = 2;
    if (!controller || !read_local(controller + OSOLV_AGENT, &agent, 8) || !agent ||
        !read_local(X4P(OSOLV_AGENT_INDEX), &index, 4) || index > 1 ||
        !read_local(agent + index * 0x1a0u + 0x190u, b, 4)) {
        return 16u;
    }
    return (b[1] ? 1u : 0u) | (b[2] ? 2u : 0u) | (b[3] ? 4u : 0u) | (b[0] ? 8u : 0u);
}
/* This step's row, after opred_frame(tick). 0: not armed. */
static int osolv_frame(uint64_t tick, char *out, size_t capacity) {
    if (!osolv_armed || !osolv_checks || !stats.slot || stats.slot > PILOT_SLOTS || !tick ||
        tick != opred_last_tick) {
        return 0;
    }
    opred_slot *p = &opred_slots[stats.slot - 1];
    const unsigned h = opred_horizon;
    const double started = osolv_now_us();
    ++osolv_frames;
    const osolv_state *post = osolv_post(tick);
    const osolv_delta *d = osolv_between(tick);
    predict_pose now, pose;
    double err[OSOLV_KINDS][2] = {{0}};
    int have[OSOLV_KINDS] = {0}, exact = 0;
    const int usable =
            post && h && h <= OSOLV_RING - 2u && !osolv_failed && predict_pose_from_bank(post->pose, &now);
    double part = osolv_now_us();
    if (usable && tick > h && osolv_chain(tick - h, tick)) {
        for (int kind = OSOLV_REAL; kind <= OSOLV_WANT_REAL; kind++) {
            if (osolv_replay(tick - h, tick, kind) && predict_pose_from_bank(osolv_work->pose, &pose)) {
                have[kind] = 1;
                err[kind][0] = predict_distance(&pose, &now);
                err[kind][1] = predict_angle(pose.r, now.r);
                const int same = osolv_bits_equal(osolv_work->pose, post->pose);
                if (kind == OSOLV_REAL) {
                    exact = same;
                }
                osolv_score((unsigned)kind, err[kind][0], err[kind][1], same);
            }
        }
    }
    osolv_us[1] = osolv_now_us() - part;
    part = osolv_now_us();
    osolv_held[tick % OSOLV_RING].tick = tick;
    osolv_held[tick % OSOLV_RING].held = p->held;
    const uint64_t from = tick - h;
    const opred_entry *base = &p->ring[from % OPRED_RING];
    if (have[OSOLV_REAL] && base->tick == from && base->u_valid && h <= OPRED_HORIZON_MAX) {
        double u[2][OPRED_HORIZON_MAX][OPRED_CHANNELS];
        predict_pose path[OSOLV_RING];
        int ready[2] = {1, osolv_held[from % OSOLV_RING].tick == from};
        unsigned differ = p->sums_differ;
        const int sums = opred_sums(&osolv_held[from % OSOLV_RING].held, base->u, &differ);
        opred_held held = osolv_held[from % OSOLV_RING].held;
        double prev[OPRED_CHANNELS], phi[OPRED_FEATURES];
        memcpy(prev, base->u, sizeof(prev));
        for (unsigned k = 0; k < h; k++) {
            const opred_entry *e = &p->ring[(from + 1u + k) % OPRED_RING];
            pstk_record r;
            if (e->tick == from + 1u + k && e->u_valid) {
                memcpy(u[0][k], e->u, sizeof(u[0][k]));
            } else {
                ready[0] = 0;
            }
            if (opred_record_applied(stats.slot, from + 1u + k, &r)) {
                opred_fold(&held, &r, NULL, NULL);
            }
            opred_features(&held, phi);
            opred_command_step(&p->cmd, prev, phi, u[1][k]);
            memcpy(prev, u[1][k], sizeof(prev));
            opred_mouse(&osolv_held[from % OSOLV_RING].held, base->u, &held, sums, u[1][k]);
        }
        for (unsigned i = 0; i < 2; i++) {
            if (ready[i] && osolv_predict(from, h, base->u, (const double (*)[OPRED_CHANNELS])u[i], path)) {
                const unsigned kind = i ? OSOLV_PEND : OSOLV_CHAN;
                have[kind] = 1;
                err[kind][0] = predict_distance(&path[h - 1], &now);
                err[kind][1] = predict_angle(path[h - 1].r, now.r);
                osolv_score(kind, err[kind][0], err[kind][1], 0);
            }
        }
    }
    if (usable || (stats.slot && osolv_free[tick % OSOLV_RING].tick == tick)) {
        if (p->checked_now) {
            have[OSOLV_NOW] = 1;
            err[OSOLV_NOW][0] = p->old_pos;
            err[OSOLV_NOW][1] = p->old_ang;
            osolv_score(OSOLV_NOW, p->old_pos, p->old_ang, 0);
        }
        if (p->checked_now && p->last_shown_pos >= 0) {
            have[OSOLV_SHOWN] = 1;
            err[OSOLV_SHOWN][0] = p->last_shown_pos;
            err[OSOLV_SHOWN][1] = p->last_shown_ang;
            osolv_score(OSOLV_SHOWN, p->last_shown_pos, p->last_shown_ang, 0);
        }
    }
    const double ended = osolv_now_us();
    osolv_us[2] = ended - part;
    osolv_us[3] = ended - started;
    if (usable) {
        ++osolv_us_n;
        for (unsigned i = 0; i < 4; i++) {
            osolv_us_sum[i] += osolv_us[i];
            if (osolv_us[i] > osolv_us_max[i]) {
                osolv_us_max[i] = osolv_us[i];
            }
        }
    }
    const unsigned char *controller = osolv_controller();
    const int moved = osolv_parent && p->parent && osolv_parent != p->parent;
    osolv_parent = p->parent;
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", tick);
    status_uint(&row, "h", h);
    status_int(&row, "call", post != NULL);
    status_int(&row, "zone", moved);
    status_uint(&row, "flight", p->raw_valid ? p->raw_flight : 2u);
    status_uint(&row, "ap", p->raw_valid ? p->raw_autopilot : 2u);
    status_uint(&row, "drive", osolv_drive(controller));
    if (status_fits(&row)) {
        status_int(&row, "drew",
                   p->solver_tick != tick                       ? 0
                   : osolv_free[tick % OSOLV_RING].tick == tick ? 2
                                                                : 1);
        status_key(&row, "corr");
        status_append_general(&row, sqrt(predict_dot3(p->correction.p, p->correction.p)), 3);
        status_append_text(&row, "/");
        status_append_general(&row, sqrt(predict_dot3(p->correction.r, p->correction.r)), 3);
    }
    if (status_fits(&row)) {
        status_uint(&row, "put", d ? d->count : 0u);
        status_key(&row, "foreign");
        status_append_uint(&row, d ? d->foreign : 0u);
        status_append_text(&row, "/");
        status_append_general(&row, d ? d->foreign_p : 0.0, 3);
        status_append_text(&row, "/");
        status_append_general(&row, d ? d->foreign_v : 0.0, 3);
        status_append_text(&row, "/");
        status_append_general(&row, d ? d->foreign_w : 0.0, 3);
        status_int(&row, "exact", have[OSOLV_REAL] ? exact : -1);
    }
    for (unsigned k = 0; k < OSOLV_KINDS; k++) {
        if (status_fits(&row)) {
            status_counted(&row, osolv_pair(status_at(&row), status_room(&row), osolv_kind_names[k], have[k],
                                            err[k][0], err[k][1]));
        }
    }
    if (post) {
        for (unsigned i = 0; i < 6; i++) {
            if (status_fits(&row)) {
                status_append_text(&row, i ? "," : " wish=");
                status_append_general(&row, osolv_wanted(post, i), 5);
            }
        }
        for (unsigned i = 0; i < 9; i++) {
            if (status_fits(&row)) {
                status_append_text(&row, i ? "," : " limits=");
                status_append_general(&row, osolv_limit(post, i < 3 ? i : i - 3u, i < 3), 5);
            }
        }
    }
    if (status_fits(&row)) {
        status_key(&row, "us");
        status_append_fixed(&row, osolv_us[0], 0);
        status_append_text(&row, "/");
        status_append_fixed(&row, osolv_us[1], 0);
        status_append_text(&row, "/");
        status_append_fixed(&row, osolv_us[2], 0);
        status_append_text(&row, "/");
        status_append_fixed(&row, osolv_us[3], 0);
    }
    return status_end(&row);
}
/* Everything X4 put in before its call of step tick (offline replays): index:word,... */
static int osolv_delta_text(uint64_t tick, char *out, size_t capacity) {
    const osolv_delta *d = osolv_armed ? osolv_between(tick) : NULL;
    if (!d) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", tick);
    status_uint(&row, "n", d->count);
    status_uint(&row, "foreign", d->foreign);
    status_key(&row, "put");
    for (unsigned i = 0; i < d->count && status_fits(&row); i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, d->index[i]);
        status_append_text(&row, ":");
        status_append_hex_u64(&row, d->value[i]);
    }
    return status_end(&row);
}
/* Part 0..49 (2048 bytes each) of the state after X4's call of this step. */
#define OSOLV_PART 2048u /* X4's log cuts a line at 8 KB */
static int osolv_dump_text(unsigned part, char *out, size_t capacity) {
    const uint64_t tick = stats.issued;
    const osolv_state *s = osolv_armed && part < sizeof(osolv_state) / OSOLV_PART ? osolv_post(tick) : NULL;
    if (!s || capacity < OSOLV_PART * 2u + 128u) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", tick);
    status_uint(&row, "part", part);
    status_hex_u64(&row, "at", (uintptr_t)osolv_work->words);
    status_hex_u64(&row, "image", (uintptr_t)image);
    status_key(&row, "bytes");
    static const char digits[] = "0123456789abcdef";
    const unsigned char *b = (const unsigned char *)s + part * OSOLV_PART;
    for (unsigned i = 0; i < OSOLV_PART; i++) {
        status_append_char(&row, digits[b[i] >> 4]);
        status_append_char(&row, digits[b[i] & 15]);
    }
    return status_length(&row);
}
static int osolv_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", osolv_armed);
    status_int(&row, "draws", osolv_draws);
    status_int(&row, "checks", osolv_checks);
    status_int(&row, "off", osolv_off);
    status_u64(&row, "switches", opred_solver_switches);
    status_int(&row, "installed", osolv_installed);
    status_text(&row, "stage", osolv_stage);
    status_u64(&row, "drawn", osolv_drawn);
    status_u64(&row, "continued", osolv_continued);
    status_u64(&row, "laid", osolv_laid);
    status_u64(&row, "free", osolv_frees);
    status_u64(&row, "apart", osolv_apart);
    status_u64(&row, "pushed", osolv_pushes);
    status_key(&row, "draw_us");
    status_append_fixed(&row, osolv_continued ? osolv_draw_sum / (double)osolv_continued : 0.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, osolv_draw_max, 0);
    status_u64(&row, "calls", osolv_calls);
    status_u64(&row, "own", osolv_own);
    status_u64(&row, "again", osolv_again);
    status_u64(&row, "frames", osolv_frames);
    status_key(&row, "one");
    status_append_u64(&row, osolv_one);
    status_append_text(&row, "/");
    status_append_u64(&row, osolv_one_exact);
    status_append_text(&row, "/");
    status_append_u64(&row, osolv_one_words);
    status_u64(&row, "skipped", osolv_one_skipped);
    status_u64(&row, "foreign", osolv_foreigns);
    status_u64(&row, "overflow", osolv_overflows);
    status_u64(&row, "bad", osolv_bad);
    status_key(&row, "us");
    for (unsigned i = 0; i < 4; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_fixed(&row, osolv_us_n ? osolv_us_sum[i] / (double)osolv_us_n : 0.0, 0);
        status_append_text(&row, "/");
        status_append_fixed(&row, osolv_us_max[i], 0);
    }
    for (unsigned k = 0; k < OSOLV_KINDS; k++) {
        if (status_fits(&row)) {
            const osolv_stat *s = &osolv_stats[k];
            const double m = s->n ? (double)s->n : 1.0;
            status_key(&row, osolv_kind_names[k]);
            status_append_u64(&row, s->n);
            status_append_text(&row, "/");
            status_append_u64(&row, s->exact);
            status_append_text(&row, "/");
            status_append_general(&row, s->sum_p / m, 4);
            status_append_text(&row, "/");
            status_append_general(&row, s->max_p, 4);
            status_append_text(&row, "/");
            status_append_general(&row, s->sum_a / m, 4);
            status_append_text(&row, "/");
            status_append_general(&row, s->max_a, 4);
        }
    }
    return status_end(&row);
}
