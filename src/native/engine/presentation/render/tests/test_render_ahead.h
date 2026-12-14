/* presentation/render/tests/test_render_ahead.h: presentation/render/render_ahead.h on synthetic flights (no X4). */
static double test_rahead_ten(void) {
    return 10.0;
}
static void test_render_ahead(void) {
    const uint64_t issued = stats.issued;
    const double body[3] = {3.0, -1.0, 7.0};
    /* The arc: ten steps of a turning ship at once, from its last step alone. */
    static const double turns[3][3] = {{0, 0, 0}, {0.004, 0.02, -0.01}, {-0.03, 0.05, 0.02}};
    for (unsigned c = 0; c < 3; c++) {
        predict_pose p;
        memset(&p, 0, sizeof(p));
        p.r[0] = p.r[4] = p.r[8] = 1;
        double rates[6], end[3];
        predict_pose before = p, five = p;
        rdisp_xf x, out;
        for (unsigned i = 0; i < 3; i++) {
            rates[i] = body[i] / PREDICT_DT;
            rates[3 + i] = turns[c][i] / PREDICT_DT;
        }
        for (unsigned k = 0; k < 15; k++) {
            if (k == 4) {
                before = p;
            }
            predict_advance(&p, rates, PREDICT_DT);
            if (k == 4) {
                five = p;
            }
        }
        double dp[3];
        for (unsigned i = 0; i < 3; i++) {
            dp[i] = five.p[i] - before.p[i];
        }
        memcpy(x.r, five.r, sizeof(x.r));
        memcpy(x.t, five.p, sizeof(x.t));
        rahead_arc(&x, dp, turns[c], 10.0, &out, end);
        double off = 0;
        for (unsigned i = 0; i < 3; i++) {
            off += fabs(out.t[i] - p.p[i]);
        }
        assert(off < 1e-6 && predict_angle(out.r, p.r) < 1e-6 &&
               fabs(rdisp_norm3(end) - rdisp_norm3(dp)) < 1e-9);
    }
    /* A ship in stage 3's items, step by step: straight on, then into a turn. Its guess comes true where nothing changes; where
     * the turn starts, the drawn ship is eased into it: no step of it is much longer or shorter than the simulated one's. */
    rahead_test_h = test_rahead_ten;
    rahead_reset();
    rahead_armed = rahead_on = 1;
    static predict_pose truth[140];
    predict_pose p;
    memset(&p, 0, sizeof(p));
    p.r[0] = p.r[4] = p.r[8] = 1;
    double rates[6] = {0, 0, 200, 0, 0, 0};
    for (unsigned k = 0; k < 140; k++) {
        truth[k] = p;
        rates[4] = k < 60 ? 0.0 : 0.4;
        predict_advance(&p, rates, PREDICT_DT);
    }
    rahead_ship *a = &rahead_ships[7];
    rdisp_item it;
    memset(&it, 0, sizeof(it));
    it.id = 99;
    it.object = it.parent = (unsigned char *)&it;
    double last[3] = {0}, worst = 0, true_step = 200.0 * PREDICT_DT;
    for (unsigned k = 1; k < 125; k++) {
        rdisp_xf f, t;
        memcpy(f.r, truth[k - 1].r, sizeof(f.r));
        memcpy(f.t, truth[k - 1].p, sizeof(f.t));
        memcpy(t.r, truth[k].r, sizeof(t.r));
        memcpy(t.t, truth[k].p, sizeof(t.t));
        memset(it.pose, 0, sizeof(it.pose));
        rdisp_xf_to(&t, it.pose);
        rdisp_motion_of(&f, &t, it.dp, it.w);
        it.moved = 1;
        stats.issued = 1000 + k;
        rahead_one(a, &it, 10.0);
        rdisp_xf drawn, back;
        rahead_pose(a, 0.0, &drawn);
        rahead_pose(a, -1.0, &back);
        double d = 0, e = 0;
        for (unsigned i = 0; i < 3; i++) {
            d += (drawn.t[i] - truth[k + 10].p[i]) * (drawn.t[i] - truth[k + 10].p[i]);
            e += (drawn.t[i] - last[i]) * (drawn.t[i] - last[i]);
        }
        if ((k > 3 && k < 50) || k > 100) {
            assert(sqrt(d) < 0.05); /* where it will be */
        }
        if (k > 3) {
            const double off = fabs(sqrt(e) - true_step);
            if (off > worst) {
                worst = off;
            }
        }
        memcpy(last, drawn.t, sizeof(last));
        double lead[3];
        rahead_lead_of(a, 0.0, 1.0, lead);
        if (k > 3 && k < 50) {
            assert(fabs(rdisp_norm3(lead) - 10 * true_step) < 0.01);
        }
    }
    assert(worst < 0.12 * true_step && !rahead_snaps);
    assert(rahead_at(8, 99) == a && !rahead_at(8, 98) && !rahead_at(0, 99));
    stats.issued += 1;
    assert(!rahead_at(8, 99));
    rdisp_xf ignored;
    assert(!rahead_shown(8, 0, &ignored));
    /* Into another zone (other axes, no motion known there for a step): the lead goes on. */
    rdisp_xf turned;
    memset(&turned, 0, sizeof(turned));
    turned.r[2] = 1;
    turned.r[4] = 1;
    turned.r[6] = -1;
    turned.t[0] = 5000;
    memset(it.pose, 0, sizeof(it.pose));
    rdisp_xf_to(&turned, it.pose);
    it.moved = 0;
    it.parent = (unsigned char *)&p;
    const uint64_t carried = rahead_carried;
    rahead_one(a, &it, 10.0);
    {
        double lead[3];
        rahead_lead_of(a, 0.0, 1.0, lead);
        assert(rahead_carried == carried + 1 &&
               fabs(rdisp_norm3(lead) - 10 * true_step) < 0.05 * 10 * true_step);
    }
    /* Far too fast: the lead stays short. */
    it.moved = 1;
    it.dp[0] = 60;
    it.dp[1] = it.dp[2] = 0;
    memset(it.w, 0, sizeof(it.w));
    stats.issued += 1;
    rahead_one(a, &it, 10.0);
    assert(fabs(a->h * 60 - RAHEAD_LEAD) < 1e-9);
    rahead_test_h = NULL;
    rahead_reset();
    rahead_armed = rahead_on = 0;
    rahead_ramp = 0;
    stats.issued = issued;
    puts("render ahead: the arc, guesses that come true, a turn eased into, zones, the lead's bound PASS");
}
