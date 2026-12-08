/* Render shots, part: bending shots to the drawn ship (the weight, gate.render_shots_bend, a
 * ship's lead) and slot 10's swaps: each shot moved on to the display time before X4's render,
 * swapped back after it. */

/* ---- Bending shots to the drawn ship ---- */

/* The part (0..1) of the own ship's lead (m) an incoming shot is drawn shifted by: rel and vel, its place and
 * its motion a step against the simulated ship; age, the steps since its first sample. Continuous along its
 * flight. */
static double rshot_bend_weight(const double rel[3], const double vel[3], double age, double lead) {
    const double vv = predict_dot3(vel, vel), tc = vv > 1e-6 ? -predict_dot3(rel, vel) / vv : 0.0;
    if (!(vv > 1e-6) || !(age >= 0) || !isfinite(tc) || !(lead < RSHOT_BEND_LEAD_MAX)) {
        return 0.0;
    }
    double part;
    if (tc > 0) {
        part = age / (age + tc);
    } else if (-tc <= age) {
        part = 1.0;
    } else {
        return 0.0; /* its closest approach was before it was there: it flies away */
    }
    double miss[3];
    for (unsigned j = 0; j < 3; j++) {
        miss[j] = rel[j] + tc * vel[j];
    }
    const double close_by = (RSHOT_BEND_FAR - rdisp_norm3(miss)) / (RSHOT_BEND_FAR - RSHOT_BEND_NEAR),
                 size = (RSHOT_BEND_LEAD_MAX - lead) / (RSHOT_BEND_LEAD_MAX - RSHOT_BEND_LEAD);
    if (!(close_by > 0)) {
        return 0.0;
    }
    return part * (close_by < 1 ? close_by : 1.0) * (size < 1 ? size : 1.0);
}
/* gate.render_shots_bend(on): before gate.render_shots; afterwards the same value only. */
static int rshot_bend_set(int on, int started) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (started) {
        return rshot_bend_rule == on;
    }
    rshot_bend_rule = on;
    return 1;
}
/* A ship's lead over the world's timeline in this call: the drawn pose minus the engine's advanced by s along
 * its step motion; 0 when that slot's ship is not drawn ahead in the camera's zone. */
static int rshot_lead_at(unsigned own, double s, double lead[3], double at[3],
                         double step[3]) { /* at: its place in that timeline; step: its motion a step */
    const unsigned j = own - 1;
    unsigned char *ship = j < PILOT_SLOTS ? pilot_slots[j].object : NULL, *parent = NULL, *block = NULL;
    float sim[16];
    if (!opred_open || !ship || !opred_open_at[j] || opred_open_object[j] != ship ||
        !sample_read(rdisp_vc(ship, rdisp_bank), &parent, 8) || parent != rdisp_zone ||
        !sample_read((const void *)opred_open_at[j], &block, 8) ||
        block != (unsigned char *)opred_blocks[j] || !sample_read(opred_open_saved[j], sim, 64) ||
        !rdisp_finite(sim)) {
        return 0;
    }
    double dp[3] = {0, 0, 0};
    int k = rdisp_items_valid ? rdisp_lookup(rdisp_gen, ship) : -1;
    if (k >= 0 && rdisp_items[rdisp_gen][k].motion && !rdisp_items[rdisp_gen][k].snap) {
        memcpy(dp, rdisp_items[rdisp_gen][k].dp, sizeof(dp));
    }
    for (unsigned i = 0; i < 3; i++) {
        step[i] = dp[i];
        at[i] = (double)sim[i] + s * dp[i];
        lead[i] = (double)opred_blocks[j][i] - at[i];
    }
    return isfinite(lead[0]) && isfinite(lead[1]) && isfinite(lead[2]) &&
           rdisp_norm3(lead) <= RDISP_SNAP_POSITION;
}

/* ---- Slot 10's swaps ---- */

static int rshot_swap_in(unsigned char *vc, unsigned char *engine, const float pose[16]) {
    if (rshot_swap_count >= RSHOT_ITEMS) {
        ++rshot_full;
        return 0;
    }
    unsigned char *mine = rshot_blocks[rshot_swap_count];
    if (!sample_read(engine, mine, RDISP_BLOCK_BYTES)) {
        return 0;
    }
    for (unsigned i = 0; i < 4; i++) {
        memcpy(mine + 16 * i, pose + 4 * i, 12);
    }
    if (InterlockedCompareExchangePointer((void *volatile *)(vc + RDISP_VC_BLOCK), mine, engine) != engine) {
        return 0;
    }
    rshot_swaps[rshot_swap_count].slot = vc + RDISP_VC_BLOCK;
    rshot_swaps[rshot_swap_count].engine = engine;
    rshot_swaps[rshot_swap_count].mine = mine;
    ++rshot_swap_count;
    return 1;
}
/* Slot 10, after rdisp_others_enter, before the original: 1 when a bullet is drawn moved. */
static int rshot_enter(void) {
    const int window = rshot_window;
    rshot_window = 0;
    rshot_swap_count = 0;
    if (!window || !rshot_armed || !InterlockedCompareExchange(&rshot_active, 0, 0) || !stats.active ||
        !rshot_valid || rshot_mode == RSHOT_PROBE) {
        return 0;
    }
    if (rshot_open) {
        ++rshot_nested;
        rshot_fail("nested");
        return 0;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const double s = rshot_s;
    const unsigned count = rshot_count[rshot_gen];
    const rshot_item *items = rshot_items[rshot_gen];
    double leads[PILOT_SLOTS][3], at[PILOT_SLOTS][3], step[PILOT_SLOTS][3];
    int lead_ok[PILOT_SLOTS];
    for (unsigned j = 0; j < PILOT_SLOTS; j++) {
        lead_ok[j] = rshot_mode == RSHOT_LEAD && rshot_lead_at(j + 1, s, leads[j], at[j], step[j]);
    }
    const unsigned me = stats.slot >= 1 && stats.slot <= PILOT_SLOTS
                                ? stats.slot
                                : 0; /* the player this client draws for */
    const int bends = rshot_bend_rule && me && lead_ok[me - 1];
    const double my_lead = bends ? rdisp_norm3(leads[me - 1]) : 0.0;
    rshot_open_thread = GetCurrentThreadId();
    rshot_open = 1;
    const double left = rahead_count ? rahead_left(s) : 0.0;
    for (unsigned i = 0; i < count; i++) {
        const rshot_item *it = &items[i];
        const int lead = it->own && it->zone == rdisp_zone &&
                         lead_ok[it->own - 1]; /* the lead is in the camera zone's coordinates */
        const int bend = bends && it->motion && it->own != me && it->zone == rdisp_zone;
        const rahead_ship *from = rahead_count && it->zone == rdisp_zone && rshot_mode == RSHOT_LEAD
                                          ? rahead_at(it->from, it->from_id)
                                          : NULL;
        const rahead_ship *to =
                rahead_count && it->zone == rdisp_zone && rshot_mode == RSHOT_LEAD && it->motion
                        ? rahead_at(it->to, it->to_id)
                        : NULL;
        if (!(it->motion && s != 0) && !lead && !bend && !from && !to) {
            continue;
        }
        unsigned char *vc = rdisp_vc(it->object, rdisp_bank), *block = NULL;
        float now[16], shown[16];
        if (rshot_live(it->id) != it->object) {
            ++rshot_gone;
            continue;
        }
        if (!sample_read(vc + RDISP_VC_BLOCK, &block, 8) || block != it->block ||
            !sample_read(block, now, 64) || memcmp(now, it->pose, 64)) {
            ++rshot_stale;
            continue;
        }
        /* Never before its first sample. */
        double se = s;
        const double earliest = -(double)(rshot_tick - it->first);
        if (se < earliest) {
            se = earliest;
            ++rshot_clamped;
        }
        rdisp_xf b, d;
        rdisp_xf_from(it->pose, &b);
        if (it->motion) {
            rdisp_advance(&b, it->dp, it->w, se, &d);
        } else {
            d = b;
        }
        double moved = it->motion ? fabs(se) * rdisp_norm3(it->dp) : 0.0, part = 0.0;
        if (bend) { /* against the simulated ship at the same display time, before any shift */
            double rel[3], vel[3];
            for (unsigned j = 0; j < 3; j++) {
                rel[j] = d.t[j] - at[me - 1][j];
                vel[j] = it->dp[j] - step[me - 1][j];
            }
            part = rshot_bend_weight(rel, vel, (double)(rshot_tick - it->first) + se, my_lead);
            if (!(part > 0) && !lead && !from && !to && s == 0) {
                continue; /* nothing to draw otherwise */
            }
        }
        if (lead) {
            const double age = ((double)(rshot_tick - it->first) + se) /
                               (gate_tick_hz ? (double)gate_tick_hz : 30.0),
                         fade = exp(-(age > 0 ? age : 0) / RSHOT_TAU);
            double shift[3];
            for (unsigned j = 0; j < 3; j++) {
                shift[j] = fade * leads[it->own - 1][j];
                d.t[j] += shift[j];
            }
            rshot_lead_last = rdisp_norm3(shift);
            if (rshot_lead_last > rshot_lead_max) {
                rshot_lead_max = rshot_lead_last;
            }
            ++rshot_own;
        }
        if (part > 0) {
            for (unsigned j = 0; j < 3; j++) {
                d.t[j] += part * leads[me - 1][j];
            }
            rshot_bend_last = part * my_lead;
            if (rshot_bend_last > rshot_bend_max) {
                rshot_bend_max = rshot_bend_last;
            }
            ++rshot_bent;
        }
        if (from ||
            to) { /* out of the drawn shooter's guns, into the drawn target; the own ship's part first */
            double lf[3] = {0}, lt[3] = {0}, wf = 0, wt = 0;
            const double steps = (double)(rshot_tick - it->first) + se;
            if (to) {
                double rel[3], vel[3];
                rdisp_xf plain = b;
                rdisp_advance(&b, it->dp, it->w, se, &plain);
                for (unsigned j = 0; j < 3; j++) {
                    rel[j] = plain.t[j] - (to->at[j] + s * to->step[j]);
                    vel[j] = it->dp[j] - to->step[j];
                }
                rahead_lead_of(to, s, left, lt);
                wt = (1.0 - part) * rshot_bend_weight(rel, vel, steps, rdisp_norm3(lt));
                if (wt > 0) {
                    ++rshot_ahead_to;
                }
            }
            if (from) {
                rahead_lead_of(from, s, left, lf);
                wf = exp(-(steps > 0 ? steps : 0) /
                         (RSHOT_TAU * (gate_tick_hz ? (double)gate_tick_hz : 30.0)));
                ++rshot_ahead_from;
            }
            for (unsigned j = 0; j < 3; j++) {
                d.t[j] += wf * lf[j] + wt * lt[j];
            }
        }
        if (moved > rshot_disp_max) {
            rshot_disp_max = moved;
        }
        memcpy(shown, it->pose, 64);
        rdisp_xf_to(&d, shown);
        if (rshot_swap_in(vc, block, shown)) {
            ++rshot_swapped;
        } else {
            ++rshot_stale;
        }
    }
    QueryPerformanceCounter(&t1);
    rshot_apply_us = rf_us(t1.QuadPart - t0.QuadPart);
    if (!rshot_swap_count) {
        rshot_open = 0;
        return 0;
    }
    ++rshot_frames;
    rshot_stage = "live";
    return 1;
}
/* After the original (also on unwind): every pointer back by compare-and-swap; one that is not ours stops the
 * gate. */
static void rshot_leave(int entered) {
    if (!entered) {
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    for (unsigned i = rshot_swap_count; i-- > 0;) {
        rdisp_swap *w = &rshot_swaps[i];
        if (InterlockedCompareExchangePointer((void *volatile *)w->slot, w->engine, w->mine) != w->mine) {
            ++rshot_foreign;
            rshot_fail("block_foreign");
        } else {
            ++rshot_restores;
        }
    }
    rshot_swap_count = 0;
    rshot_open = 0;
    QueryPerformanceCounter(&t1);
    rshot_apply_us += rf_us(t1.QuadPart - t0.QuadPart);
    rshot_apply_us_sum += rshot_apply_us;
    if (rshot_apply_us > rshot_apply_us_max) {
        rshot_apply_us_max = rshot_apply_us;
    }
}
