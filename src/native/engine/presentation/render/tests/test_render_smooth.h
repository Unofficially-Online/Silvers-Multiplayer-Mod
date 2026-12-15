/* What moves on screen frame by frame (presentation/render/render_smooth.h) and the pacing of the extra frames (presentation/render/render_frames.h,
 * presentation/render/render_midstep.h: native_gate_render_pacing), on fake engine memory (the render display test's world, plus a
 * second zone with a ship, a sector child that is no zone and a part of the own ship) through the real render wrapper:
 * the step's sample, the shares of a step per frame for objects a display layer moves and for those none moves, still
 * frames, the camera, the status parts, the reads-only property; the frame cap, the late spacing, a render-only frame's
 * presentation, the midstep's rule, place and anchor. Synthetic: no X4 code runs. */
enum {
    TRSM_ZONE2,
    TRSM_FAR,
    TRSM_PART,
    TRSM_COUNT
};
static __declspec(align(16)) unsigned char test_rsm_objects[TRSM_COUNT][0x200],
        test_rsm_blocks[TRSM_COUNT][RDISP_BLOCK_BYTES];
static unsigned char *test_rsm_sector_children[3], *test_rsm_zone2_children[1], *test_rsm_ship_children[1];
static int test_rsm_is_a(void *object, int cls) {
    return cls == RDISP_ZONE_CLASS &&
           (object == test_rd_objects[TRD_ZONE] || object == test_rsm_objects[TRSM_ZONE2]);
}
static unsigned char *test_rsm_vc(unsigned char *object) {
    return object + RDISP_VC + TRD_BANK * RDISP_VC_STRIDE;
}
static void test_rsm_put(unsigned char *block, int axis, double angle, double x, double y, double z) {
    rdisp_xf p;
    float f[16];
    test_rd_xf(&p, axis, angle, x, y, z);
    test_rd_floats(&p, f);
    memcpy(block, f, 64);
}
static void test_rsm_children(unsigned char *object, unsigned char **list, unsigned n) {
    unsigned char **children = (unsigned char **)(test_rsm_vc(object) + RDISP_VC_CHILDREN);
    children[0] = (unsigned char *)list;
    children[1] = (unsigned char *)(list + n);
}
static void test_rsm_engine(void) {
    test_rd_engine();
    memset(test_rsm_objects, 0, sizeof(test_rsm_objects));
    memset(test_rsm_blocks, 0, sizeof(test_rsm_blocks));
    unsigned char *parents[TRSM_COUNT] = {test_rd_objects[TRD_SECTOR], test_rsm_objects[TRSM_ZONE2],
                                          test_rd_objects[TRD_SHIP]};
    for (unsigned i = 0; i < TRSM_COUNT; i++) {
        *(uint64_t *)(test_rsm_objects[i] + RDISP_ID) = 0x2000 + i;
        *(unsigned char **)test_rsm_vc(test_rsm_objects[i]) = parents[i];
        *(unsigned char **)(test_rsm_vc(test_rsm_objects[i]) + RDISP_VC_BLOCK) = test_rsm_blocks[i];
    }
    test_rsm_sector_children[0] = test_rd_objects[TRD_ZONE];
    test_rsm_sector_children[1] = test_rsm_objects[TRSM_ZONE2];
    test_rsm_sector_children[2] = test_rd_objects[TRD_ELSEWHERE];
    test_rsm_zone2_children[0] = test_rsm_objects[TRSM_FAR];
    test_rsm_ship_children[0] = test_rsm_objects[TRSM_PART];
    test_rsm_children(test_rd_objects[TRD_SECTOR], test_rsm_sector_children, 3);
    test_rsm_children(test_rsm_objects[TRSM_ZONE2], test_rsm_zone2_children, 1);
    test_rsm_children(test_rd_objects[TRD_SHIP], test_rsm_ship_children, 1);
}
/* Step n of the added things: the second zone stands 5 km off, its ship flies 20 m a step, the sector's own child 5 m a step,
 * the own ship's part turns 0.01 rad a step. */
static void test_rsm_world(double n) {
    test_rsm_put(test_rsm_blocks[TRSM_ZONE2], 0, 0.3, 6000, 2000, 3000);
    test_rsm_put(test_rsm_blocks[TRSM_FAR], 1, 0, 100 + 20 * n, 0, 0);
    test_rsm_put(test_rsm_blocks[TRSM_PART], 1, 0.01 * n, 0, 2, 0);
    test_rsm_put(test_rd_blocks[TRD_ELSEWHERE], 0, 0.7, -400 + 5 * n, 0, 90);
}
static void test_rsm_step(uint64_t tick, double n) {
    test_rsm_world(n);
    test_rd_step(tick, n);
}
static uint64_t test_rsm_hist(unsigned cat, unsigned from, unsigned to) {
    uint64_t sum = 0;
    for (unsigned b = from; b <= to; b++) {
        sum += rsm_cats[cat].hist[b];
    }
    return sum;
}
/* A failed check of the flow prints what was measured (the line, every category, the clock) and the test goes on to its
 * end, where it fails: one run names every difference. */
static unsigned test_rsm_failed;
static void test_rsm_dump(int line, const char *what) {
    ++test_rsm_failed;
    printf("render smooth FAILED line %d: %s\n  seq=%llu frames=%llu/%llu/%llu measured=%llu stalls=%llu samples=%llu fail=%llu valid=%d s_time=%.9f last_d=%.9f tracked=%u/%u/%u/%u count=%u\n",
           line, what, (unsigned long long)rsm_seq, (unsigned long long)rsm_frames[0],
           (unsigned long long)rsm_frames[1], (unsigned long long)rsm_frames[2],
           (unsigned long long)rsm_measured, (unsigned long long)rsm_clock_stalls,
           (unsigned long long)rsm_samples, (unsigned long long)rsm_sample_fail, rsm_valid, rdisp_s_time,
           rsm_last_d, rsm_tracked[RSM_ZONE], rsm_tracked[RSM_FAR], rsm_tracked[RSM_NEAR],
           rsm_tracked[RSM_SHOT], rsm_count[rsm_gen]);
    for (unsigned c = 0; c < RSM_CATS; c++) {
        const rsm_cat *k = &rsm_cats[c];
        printf("  %s frames=%llu still_frames=%llu n=%llu still=%llu back=%llu err2=%.9f m_max=%.6f mrad_max=%.6f hist:",
               rsm_names[c], (unsigned long long)k->frames, (unsigned long long)k->still_frames,
               (unsigned long long)k->n, (unsigned long long)k->still, (unsigned long long)k->back, k->err2,
               k->m_max, k->mrad_max);
        for (unsigned b = 0; b <= RSM_BINS; b++) {
            if (k->hist[b]) {
                printf(" %u:%llu", b, (unsigned long long)k->hist[b]);
            }
        }
        printf("\n");
    }
    fflush(stdout);
}
#define TRSM_CHECK(c)                    \
    do {                                 \
        if (!(c))                        \
            test_rsm_dump(__LINE__, #c); \
    } while (0)
static void test_rsm_flow(int motion) {
    unsigned saved_hz = gate_tick_hz, saved_fps = rf_fps;
    int saved_mode = render_rng_mode;
    uint64_t saved_issued = stats.issued;
    gate_tick_hz = 30;
    rf_fps = 60;
    stats.active = 1;
    render_rng_mode = RENDER_RNG_SPLIT;
    rf_ready_flag = 1;
    rdisp_is_a_override = test_rsm_is_a;
    const int64_t saved_unit = InterlockedExchange64(&rmid_unit, 0), saved_due = rf_plan_due;
    rf_plan_due = 0;
    const int saved_wide = rdisp_wide_on;
    rdisp_wide_on =
            0; /* stage 3 of the camera's zone alone: what no layer moves stands still (the measurement's own cases) */
    test_rsm_engine();
    test_rd_reset(motion ? RDISP_EXTRAPOLATE : RDISP_OFF, motion ? RDISP_EXTRAPOLATE : RDISP_OFF);
    if (!motion) {
        rdisp_armed = 0;
        rdisp_active = 0;
    }
    TRSM_CHECK(!rsm_arm(2) && rsm_arm(0) && rsm_arm(1) && rsm_armed);
    rsm_tick = UINT64_MAX;
    rsm_seq = 0;
    memset(rsm_frames, 0, sizeof(rsm_frames));
    rsm_measured = rsm_clock_stalls = rsm_samples = rsm_sample_fail = rsm_no_zone = rsm_capped =
            rsm_reparented = rsm_bank_changed = 0;
    rsm_adv_sum = 0;
    unsigned char before[TRSM_COUNT][RDISP_BLOCK_BYTES], objects[TRSM_COUNT][0x200];
    /* The first step is history only; the second has every object's step. */
    test_rsm_step(10, 1);
    TRSM_CHECK(rsm_samples == 1 && rsm_valid && rsm_count[rsm_gen] == 6 && !rsm_measured && rsm_cam.valid &&
               rsm_cam.zi == 2 && !rsm_cam.moving);
    test_rsm_step(11, 2);
    memcpy(before, test_rsm_blocks, sizeof(before));
    memcpy(objects, test_rsm_objects, sizeof(objects));
    TRSM_CHECK(rsm_samples == 2 && rsm_measured == 1 && rsm_tracked[RSM_ZONE] == 2 &&
               rsm_tracked[RSM_FAR] == 2 && rsm_tracked[RSM_NEAR] == 1 && !rsm_tracked[RSM_SHOT]);
    TRSM_CHECK(rsm_cam.moving && rsm_cam.turning && fabs(rsm_cam.step_m - 30.0) < 0.5);
    /* The step frame showed a whole step of everything. */
    TRSM_CHECK(rsm_cats[RSM_ZONE].n == 2 && rsm_cats[RSM_FAR].n == 2 && rsm_cats[RSM_NEAR].n == 1 &&
               rsm_cats[RSM_CAMT].n == 1 && rsm_cats[RSM_CAMR].n == 1);
    TRSM_CHECK(test_rsm_hist(RSM_ZONE, 15, 16) == 2 && test_rsm_hist(RSM_FAR, 15, 16) == 2 &&
               test_rsm_hist(RSM_NEAR, 15, 16) == 1 && test_rsm_hist(RSM_CAMT, 15, 16) == 1);
    TRSM_CHECK(rsm_cats[RSM_ZONE].err2 < 1e-4 && rsm_cats[RSM_FAR].err2 < 1e-4 && !rsm_cats[RSM_ZONE].still &&
               !rsm_cats[RSM_FAR].still);
    TRSM_CHECK(fabs(rsm_cats[RSM_FAR].m_max - 20.0) < 1e-3 && rsm_cats[RSM_FAR].mrad_max > 3.0 &&
               rsm_cats[RSM_FAR].mrad_max < 6.0); /* 20 m at about 5 km */
    /* A render-only frame half a step on. With the display layers: the camera zone's ships and the camera move half a step,
     * what no layer moves (the other zone's ship, the sector's child, the own ship's part) stands. Without: everything stands. */
    test_rd_render(0.5);
    /* Reads only: the added things' blocks and objects are as the test wrote them (the world's own are the display
     * layers', checked by their tests: every swap is back). */
    TRSM_CHECK(!memcmp(before, test_rsm_blocks, sizeof(before)) &&
               !memcmp(objects, test_rsm_objects, sizeof(objects)) && test_rd_engine_blocks());
    TRSM_CHECK(rsm_frames[0] == 2 && rsm_frames[1] == 1 && rsm_measured == 2 && rsm_samples == 2);
    TRSM_CHECK(rsm_cats[RSM_FAR].n == 4 && rsm_cats[RSM_FAR].still == 2 && rsm_cats[RSM_FAR].frames == 2 &&
               rsm_cats[RSM_FAR].still_frames == 1 && rsm_cats[RSM_FAR].hist[0] == 2);
    TRSM_CHECK(rsm_cats[RSM_NEAR].n == 2 && rsm_cats[RSM_NEAR].still == 1 &&
               fabs(rsm_cats[RSM_FAR].err2 - 0.5) < 1e-4);
    if (motion) {
        TRSM_CHECK(rsm_cats[RSM_ZONE].n == 4 && !rsm_cats[RSM_ZONE].still &&
                   test_rsm_hist(RSM_ZONE, 7, 8) == 2 && rsm_cats[RSM_ZONE].err2 < 1e-4 &&
                   !rsm_cats[RSM_ZONE].still_frames);
        TRSM_CHECK(rsm_cats[RSM_CAMT].n == 2 && !rsm_cats[RSM_CAMT].still &&
                   test_rsm_hist(RSM_CAMT, 7, 8) == 1 && rsm_cats[RSM_CAMR].n == 2 &&
                   !rsm_cats[RSM_CAMR].still);
    } else {
        TRSM_CHECK(rsm_cats[RSM_ZONE].n == 4 && rsm_cats[RSM_ZONE].still == 2 &&
                   rsm_cats[RSM_ZONE].still_frames == 1 && rsm_cats[RSM_CAMT].still == 1 &&
                   rsm_cats[RSM_CAMR].still == 1);
    }
    /* The next step frame: the moved ones go the other half, the others the whole step at once. */
    test_rsm_step(12, 3);
    TRSM_CHECK(rsm_measured == 3 && rsm_cats[RSM_FAR].n == 6 && rsm_cats[RSM_FAR].still == 2 &&
               test_rsm_hist(RSM_FAR, 15, 16) == 4 && fabs(rsm_cats[RSM_FAR].err2 - 1.0) < 1e-4);
    if (motion) {
        TRSM_CHECK(rsm_cats[RSM_ZONE].n == 6 && test_rsm_hist(RSM_ZONE, 7, 8) == 4 &&
                   rsm_cats[RSM_ZONE].err2 < 1e-4 && test_rsm_hist(RSM_CAMT, 7, 8) == 2 &&
                   !rsm_cats[RSM_ZONE].back);
    } else {
        TRSM_CHECK(rsm_cats[RSM_ZONE].n == 6 && test_rsm_hist(RSM_ZONE, 15, 16) == 4 &&
                   fabs(rsm_cats[RSM_ZONE].err2 - 1.0) < 1e-4);
    }
    /* A second render-only frame at the same display time: the clock stalled, the frame is counted and left out. */
    test_rd_render(0.5);
    uint64_t n = rsm_cats[RSM_FAR].n;
    test_rd_render(0.5);
    TRSM_CHECK(rsm_clock_stalls == 1 && rsm_cats[RSM_FAR].n == n && rsm_measured == 5);
    /* A step that is not the next one: no steps from the old sample. */
    test_rsm_step(20, 4);
    TRSM_CHECK(!rsm_tracked[RSM_ZONE] && !rsm_tracked[RSM_FAR] && !rsm_cam.moving && rsm_valid);
    TRSM_CHECK(!memcmp(objects, test_rsm_objects, sizeof(objects)) && test_rd_engine_blocks());
    /* The status parts. */
    char out[1024];
    TRSM_CHECK(rsm_status(out, sizeof(out), 0) && strstr(out, "armed=1 valid=1 frames=4/3/0 ") &&
               strstr(out, " samples=4 ") && !rsm_status(out, sizeof(out), RSM_CATS + 1));
    TRSM_CHECK(rsm_status(out, sizeof(out), RSM_FAR + 1) && !strncmp(out, "cat=far n=", 10) &&
               strstr(out, " hist=4,0,"));
    TRSM_CHECK(rsm_cats[RSM_FAR].m_max == 0 && rsm_status(out, sizeof(out), RSM_SHOT + 1) &&
               !strncmp(out, "cat=shot n=0/0/0/0/0/0/0/0/0 hist=0,", 35));
    TRSM_CHECK(!rsm_status(out, 40, 1));
    /* A short histogram must leave all three maxima for the next complete read. */
    rsm_cat *shot = &rsm_cats[RSM_SHOT];
    rsm_note(shot, 2.5, -0.25, 0.25, 1, 4, 0.125);
    TRSM_CHECK(shot->hist[RSM_BINS] == 1 && shot->still == 1 && shot->back == 1 && shot->err2 == 0.25);
    int written = rsm_status(out, sizeof(out), RSM_SHOT + 1);
    TRSM_CHECK(written > 0 && (size_t)written == strlen(out) && strstr(out, "/250000/2500/4000/125 hist="));
    shot->share_max = 2.5;
    shot->m_max = 4;
    shot->mrad_max = 0.125;
    char exact[sizeof(out)];
    TRSM_CHECK(written > 0 && (size_t)written < sizeof(exact) &&
               !rsm_status(exact, (size_t)written, RSM_SHOT + 1));
    TRSM_CHECK(shot->share_max == 2.5 && shot->m_max == 4 && shot->mrad_max == 0.125);
    TRSM_CHECK(written > 0 && (size_t)written < sizeof(exact) &&
               rsm_status(exact, (size_t)written + 1, RSM_SHOT + 1) == written && !strcmp(out, exact));
    TRSM_CHECK(!shot->share_max && !shot->m_max && !shot->mrad_max && shot->hist[RSM_BINS] == 1);
    /* A bank switch invalidates the interval but does not consume the step sample. */
    uint64_t old_seq = rsm_seq, changed = rsm_bank_changed;
    unsigned previous_bank = rsm_bank;
    rsm_bank ^= 1;
    rsm_frame();
    TRSM_CHECK(rsm_seq == old_seq + 1 && rsm_bank_changed == changed + 1 && !rsm_have_last && rsm_valid);
    rsm_bank = previous_bank;
    /* No camera bank: the sample fails, nothing is measured; not armed: nothing at all. */
    *(unsigned char **)(X4P(RDISP_UNIVERSE)) = NULL;
    stats.issued = 21;
    test_rd_slot10(0);
    TRSM_CHECK(rsm_sample_fail == 1 && !rsm_valid && !rsm_cam.valid && !rsm_cam.drawn_valid);
    TRSM_CHECK(!rsm_count[0] && !rsm_count[1] && !rsm_have_last);
    *(unsigned char **)(X4P(RDISP_UNIVERSE)) = test_rd_universe;
    TRSM_CHECK(rsm_arm(0));
    uint64_t samples = rsm_samples, seq = rsm_seq;
    test_rsm_step(22, 5);
    test_rd_render(0.5);
    TRSM_CHECK(rsm_samples == samples && rsm_seq == seq);
    rdisp_restore();
    rdisp_armed = 0;
    rdisp_active = 0;
    rdisp_camera_mode = rdisp_motion_mode = RDISP_OFF;
    rdisp_stage = "off";
    rdisp_is_a_override = NULL;
    rdisp_cam_reset();
    rdisp_items_reset();
    rf_ready_flag = 0;
    rf_gap_first = rf_interval = rf_estimate = rf_frame_start = 0;
    rdisp_wide_on = saved_wide;
    *(unsigned char **)(X4P(RDISP_UNIVERSE)) = NULL;
    *(uint32_t *)(X4P(RDISP_VIEW_INDEX)) = 0;
    gate_tick_hz = saved_hz;
    rf_fps = saved_fps;
    render_rng_mode = saved_mode;
    stats.issued = saved_issued;
    stats.active = 0;
    InterlockedExchange64(&rmid_unit, saved_unit);
    rf_plan_due = saved_due;
    assert(!test_rsm_failed);
}
/* The cap, the late spacing and a render-only frame's presentation (presentation/render/render_frames.h). */
static void test_rsm_pacing(void) {
    const int64_t f = rf_freq(), ms = f / 1000;
    int64_t at = 0;
    int late = 0;
    assert(rf_cap(240, 0, 0, 1, 60, RF_PACING_EVEN) == 240 &&
           rf_cap(240, 120, 0, 1, 60, RF_PACING_EVEN) == 120 &&
           rf_cap(240, 0, 144, 1, 60, RF_PACING_EVEN) == 144);
    assert(rf_cap(240, 0, 30, 1, 60, RF_PACING_EVEN) ==
           240); /* a display that reports under 50 Hz sets no cap */
    assert(rf_cap(240, 0, 240, 0, 60, RF_PACING_EVEN) == 60 &&
           rf_cap(240, 0, 240, 0, 0, RF_PACING_EVEN) == 240 &&
           rf_cap(48, 0, 240, 0, 60, RF_PACING_EVEN) == 48);
    assert(rf_cap(240, 0, 60, 0, 60, RF_PACING_CLASSIC) == 240 &&
           rf_cap(240, 90, 60, 0, 60, RF_PACING_CLASSIC) == 90 && rf_cap(0, 0, 0, 1, 0, RF_PACING_EVEN) == 1);
    assert(rf_cap(240, 0, 144, 0, 60, RF_PACING_FRAMES) == 60);
    /* The arm: before the start any mode, afterwards the same values only. */
    assert(rf_pacing == RF_PACING_EVEN && rf_background_fps == RF_BACKGROUND_FPS);
    assert(!rf_pacing_arm(RF_PACING_FRONT + 1, 0, 0, 0) && !rf_pacing_arm(-1, 0, 0, 0) &&
           !rf_pacing_arm(RF_PACING_EVEN, -1, 0, 0) && !rf_pacing_arm(RF_PACING_EVEN, 60.5, 0, 0) &&
           !rf_pacing_arm(RF_PACING_EVEN, 361, 0, 0));
    assert(!rf_pacing_arm(RF_PACING_EVEN, 0, 30, 0) && !rf_pacing_arm(RF_PACING_EVEN, 0, 59.9, 0) &&
           !rf_pacing_arm(RF_PACING_EVEN, 0, 1001, 0));
    assert(rf_pacing_arm(RF_PACING_FRONT, 0, 0, 0) && rf_pacing == RF_PACING_FRONT &&
           !rf_pacing_arm(RF_PACING_FRONT + 1, 0, 0, 0));
    assert(rf_pacing_arm(RF_PACING_FRAMES, 120, 0, 0) && rf_pacing == RF_PACING_FRAMES &&
           rf_background_fps == 120 && !rf_refresh_test);
    assert(rf_pacing_arm(RF_PACING_FRAMES, 120, 0, 1) && !rf_pacing_arm(RF_PACING_EVEN, 120, 0, 1) &&
           !rf_pacing_arm(RF_PACING_FRAMES, 0, 0, 1) && !rf_pacing_arm(RF_PACING_FRAMES, 120, 144, 1));
    /* A test's display: that refresh rate, the window taken as the foreground one, whatever the real display. */
    {
        const DWORD saved_main = main_thread;
        const unsigned saved_fps = rf_fps;
        assert(rf_pacing_arm(RF_PACING_EVEN, 0, 144, 0) && rf_refresh_test == 144);
        main_thread = GetCurrentThreadId();
        rf_fps = 240;
        X4P(RF_LIMIT_ENABLED)[0] = 0;
        rf_focused = 0;
        assert(rf_frame_interval() == rf_freq() / 144 && rf_eff_fps == 144 && rf_refresh == 144 &&
               rf_focused == 1);
        main_thread = saved_main;
        rf_fps = saved_fps;
        rf_refresh = 0;
    }
    assert(rf_pacing_arm(RF_PACING_CLASSIC, 0, 0, 0) && rf_pacing == RF_PACING_CLASSIC &&
           rf_background_fps == RF_BACKGROUND_FPS && !rf_refresh_test &&
           rf_pacing_arm(RF_PACING_EVEN, 0, 0, 0));
    /* A late frame (no permit, the step overdue) keeps 1/60 s from the previous frame at any cap; a frame that fits does not. */
    rf_plan_in in = {0, 100 * ms, 100 * ms, 98 * ms, f / 240, 8 * ms, f / 60};
    assert(rf_plan(&in, &at, &late) == RF_PLAN_RENDER && late && at == 98 * ms + f / 60);
    in.last_start = 50 * ms;
    assert(rf_plan(&in, &at, &late) == RF_PLAN_RENDER && late && at == in.now);
    in.last_start = 98 * ms;
    in.due = in.now + 20 * ms;
    assert(rf_plan(&in, &at, &late) == RF_PLAN_RENDER && !late && at == 98 * ms + f / 240);
    in.held = 1;
    in.due = in.now;
    assert(rf_plan(&in, &at, &late) == RF_PLAN_STEP);
    in.held = 0;
    in.late_interval = 0;
    assert(rf_plan(&in, &at, &late) == RF_PLAN_RENDER && late && at == 98 * ms + f / 240);
    /* When the picture of a render-only frame is shown. */
    const int64_t s_interval = rf_interval, s_estimate = rf_estimate, s_start = rf_frame_start,
                  s_due = rf_plan_due, s_first = rf_gap_first, t = 1000 * ms;
    unsigned saved_hz = gate_tick_hz;
    rf_interval = f / 240;
    rf_estimate = 9 * ms;
    rf_frame_start = t;
    rf_plan_due = 0;
    assert(rf_present_estimate() == t + f / 60); /* the step overdue: the next late frame, 1/60 s on */
    rf_estimate = 20 * ms;
    assert(rf_present_estimate() == t + 20 * ms);
    rf_estimate = 9 * ms;
    rf_plan_due = t + 30 * ms;
    assert(rf_present_estimate() == t + 9 * ms); /* one more fits: its start */
    rf_plan_due = t + 15 * ms;
    assert(rf_present_estimate() == t + 15 * ms); /* none fits: the step's FrameTick at its due time */
    rf_plan_due = t + 5 * ms;
    assert(rf_present_estimate() == t + 9 * ms); /* never before this frame's own end */
    rf_interval = f / 60;
    rf_plan_due = t + 30 * ms;
    assert(rf_present_estimate() == t + f / 60);
    rf_plan_due = t + 20 * ms;
    assert(rf_present_estimate() == t + 20 * ms);
    gate_tick_hz = 30;
    rf_gap_first = t - 10 * ms;
    assert(fabs(rdisp_time_offset() - 0.9) < 1e-4); /* 30 ms after the step's picture */
    /* Below the tick rate the unit is the steps' period: the same 30 ms are 0.45 of a step at 15 steps a second. */
    {
        const int64_t step = f / 30, s_unit = InterlockedCompareExchange64(&rmid_unit, 0, 0);
        assert(rmid_unit_next(0, 50 * ms, step) == 50 * ms &&
               rmid_unit_next(40 * ms, 80 * ms, step) == 50 * ms &&
               rmid_unit_next(40 * ms, 10 * ms, step) == (3 * 40 * ms + step) / 4);
        assert(rmid_unit_next(40 * ms, 0, step) == 40 * ms && rmid_unit_next(40 * ms, 80 * ms, 0) == 40 * ms);
        InterlockedExchange64(&rmid_unit, 0);
        assert(rdisp_unit(step) == step);
        InterlockedExchange64(&rmid_unit, step + step / 100);
        assert(rdisp_unit(step) == step); /* within 2% of the tick: the tick */
        InterlockedExchange64(&rmid_unit, 20 * step);
        assert(rdisp_unit(step) == RF_PERIOD_TICKS * step);
        InterlockedExchange64(&rmid_unit, 2 * step);
        assert(rdisp_unit(step) == 2 * step && fabs(rdisp_time_offset() - 0.45) < 1e-4);
        rf_pacing = RF_PACING_CLASSIC;
        assert(rdisp_unit(step) == step);
        rf_pacing = RF_PACING_EVEN;
        /* The steps' periods reach it: under 'even' up to RF_PERIOD_TICKS ticks, under 'classic' under 2 (a longer one is a stall). */
        const int64_t s_last = rmid_last_step_start, s_start = rmid_step_start, s_period = rmid_period,
                      s_b = rmid_busy_us, s_bm = rmid_busy_mean_us;
        const uint64_t s_notes = rmid_busy_notes;
        InterlockedExchange64(&rmid_unit, 0);
        rmid_last_step_start = t;
        rmid_step_begin(t + 3 * step);
        assert(InterlockedCompareExchange64(&rmid_unit, 0, 0) == 3 * step && rmid_busy_notes == s_notes + 1);
        rmid_step_begin(t + 3 * step + 9 * step);
        assert(InterlockedCompareExchange64(&rmid_unit, 0, 0) == 3 * step && rmid_busy_notes == s_notes + 1);
        rf_pacing = RF_PACING_CLASSIC;
        rmid_step_begin(t + 15 * step);
        assert(InterlockedCompareExchange64(&rmid_unit, 0, 0) == 3 * step && rmid_busy_notes == s_notes + 1);
        rf_pacing = RF_PACING_EVEN;
        { /* The pass stride's phases (2: a step with the passes' join, a step without): each keeps its own period and
           * unit; the step that begins takes its phase's, the render-only frames of its gap the next one's. */
            const unsigned s_stride = mt_stride, s_wn = rmid_window_n, s_wat = rmid_window_at,
                           s_wsize = rmid_window_size;
            const uint64_t s_index = rmid_step_index, s_wsum = rmid_window_sum_us, s_lastgap = rf_last_gap;
            const int64_t s_est = rmid_estimate, s_int = rf_interval, s_due = rmid_due,
                          s_wmean = InterlockedCompareExchange64(&rmid_window_mean_us, 0, 0);
            uint64_t s_window[RMID_RATE_MAX];
            memcpy(s_window, rmid_window, sizeof(s_window));
            rf_last_gap = 0;
            mt_stride = 2;
            rmid_step_index = 0;
            memset(rmid_period_ph, 0, sizeof(rmid_period_ph));
            memset(rmid_unit_ph, 0, sizeof(rmid_unit_ph));
            InterlockedExchange64(&rmid_unit, 0);
            rmid_last_step_start = 0;
            int64_t pa = t;
            rmid_step_begin(pa); /* step 1 begins (phase 1) */
            for (unsigned i = 0; i < 6; i++) {
                pa += (i & 1) ? 3 * step : step + step / 2;
                rmid_step_begin(pa);
            } /* phase 1 lasts 1.5 ticks, phase 0 lasts 3 */
            assert(rmid_period_ph[1] == step + step / 2 && rmid_period_ph[0] == 3 * step &&
                   rmid_unit_ph[1] == step + step / 2 && rmid_unit_ph[0] == 3 * step);
            /* step 7 begins: phase 1 */
            assert(rmid_step_index == 7 &&
                   InterlockedCompareExchange64(&rmid_unit, 0, 0) == step + step / 2 &&
                   InterlockedCompareExchange64(&rmid_period_cur, 0, 0) == step + step / 2);
            assert(InterlockedCompareExchange64(&rmid_unit_gap, 0, 0) == 3 * step &&
                   rdisp_unit(step) == step + step / 2 && rdisp_unit_gap(step) == 3 * step);
            rmid_step_start = pa;
            rmid_estimate = 2 * ms;
            rf_interval = f / 240;
            InterlockedExchange64(&rmid_busy_mean_us, 0);
            assert(rmid_due_plan(pa + 3 * ms) && rmid_due == pa + (step + step / 2) / 2 &&
                   fabs(rmid_s - 0.5) < 1e-3); /* the middle of a short step */
            pa += step + step / 2;
            rmid_step_begin(pa);
            rmid_step_start = pa;
            InterlockedExchange64(&rmid_busy_mean_us, 0); /* step 8: phase 0 */
            assert(InterlockedCompareExchange64(&rmid_unit, 0, 0) == 3 * step &&
                   InterlockedCompareExchange64(&rmid_unit_gap, 0, 0) == step + step / 2);
            assert(rmid_due_plan(pa + 3 * ms) && rmid_due == pa + 3 * step / 2 &&
                   fabs(rmid_s - 0.5) < 1e-3); /* the middle of a long one */
            /* no stride: one mean as before, no gap unit */
            mt_stride = 1;
            pa += 3 * step;
            rmid_step_begin(pa);
            assert(!InterlockedCompareExchange64(&rmid_period_cur, 0, 0) &&
                   !InterlockedCompareExchange64(&rmid_unit_gap, 0, 0) &&
                   rdisp_unit_gap(step) == rdisp_unit(step));
            mt_stride = s_stride;
            rmid_step_index = s_index;
            memset(rmid_period_ph, 0, sizeof(rmid_period_ph));
            memset(rmid_unit_ph, 0, sizeof(rmid_unit_ph));
            rmid_estimate = s_est;
            rf_interval = s_int;
            rmid_due = s_due;
            rf_last_gap = s_lastgap;
            memcpy(rmid_window, s_window, sizeof(s_window));
            rmid_window_n = s_wn;
            rmid_window_at = s_wat;
            rmid_window_size = s_wsize;
            rmid_window_sum_us = s_wsum;
            InterlockedExchange64(&rmid_window_mean_us, s_wmean);
            InterlockedExchange64(&rmid_period_cur, 0);
            InterlockedExchange64(&rmid_unit_gap, 0);
        }
        InterlockedExchange64(&rmid_unit, s_unit);
        rmid_last_step_start = s_last;
        rmid_step_start = s_start;
        rmid_period = s_period;
        InterlockedExchange64(&rmid_busy_us, s_b);
        InterlockedExchange64(&rmid_busy_mean_us, s_bm);
        rmid_busy_notes = s_notes;
    }
    rf_pacing = RF_PACING_CLASSIC;
    assert(rf_present_estimate() == t + f / 60 && fabs(rdisp_time_offset() - 0.8) < 1e-4);
    rf_pacing = RF_PACING_EVEN;
    rf_interval = s_interval;
    rf_estimate = s_estimate;
    rf_frame_start = s_start;
    rf_plan_due = s_due;
    rf_gap_first = s_first;
    gate_tick_hz = saved_hz;
}
/* a counter frequency that 1000 does not divide */
#define TRSM_NEAR(a, b) (llabs((long long)((a) - (b))) <= (long long)(ms / 50))
/* The midstep with the pacing (presentation/render/render_midstep.h): who draws it while the session is behind, where, from which anchor. */
static void test_rsm_midstep(void) {
    const char *why = "-";
    /* On time: the old rule whatever the pacing. */
    assert(rmid_fits_paced(31000, 33333, 34000, 2400, RF_PACING_FRONT, &why) && !strcmp(why, "-"));
    assert(!rmid_fits_paced(41700, 33333, 34000, 2400, RF_PACING_FRONT, &why) && !strcmp(why, "budget"));
    /* Behind: 'classic' skips; 'even' draws on a PC whose own work and the midstep fit in 85% of the session's period. */
    why = "-";
    assert(!rmid_fits_paced(20000, 33333, 50000, 2400, RF_PACING_CLASSIC, &why) && !strcmp(why, "behind"));
    why = "-";
    assert(rmid_fits_paced(20000, 33333, 50000, 2400, RF_PACING_FRONT, &why) && !strcmp(why, "slack"));
    why = "-";
    assert(!rmid_fits_paced(45000, 33333, 50000, 2400, RF_PACING_EVEN, &why) &&
           !strcmp(why, "behind")); /* the PC that holds the session back */
    why = "-";
    assert(rmid_fits_paced(38500, 33333, 50000, 0, RF_PACING_FRONT, &why) &&
           !strcmp(why, "slack")); /* no cost measured: 3 ms */
    why = "-";
    assert(rmid_fits_paced(20000, 33333, 50000, 2400, RF_PACING_EVEN, &why) && !strcmp(why, "slack"));
    why = "-";
    assert(!rmid_fits_paced(38501, 33333, 50000, 0, RF_PACING_EVEN, &why) && !strcmp(why, "behind"));
    why = "-";
    assert(!rmid_fits_paced(0, 33333, 50000, 2400, RF_PACING_FRONT, &why) &&
           !strcmp(why, "behind")); /* its work unknown */
    /* 'front' is the window in front: the midstep also on the PC that holds the session back, within 8% of the step period. */
    why = "-";
    assert(rmid_fits_paced(45000, 33333, 50000, 2400, RF_PACING_FRONT, &why) && !strcmp(why, "front"));
    why = "-";
    assert(rmid_fits_paced(38501, 33333, 50000, 0, RF_PACING_FRONT, &why) &&
           !strcmp(why, "front")); /* 3 ms of 50 */
    why = "-";
    assert(rmid_fits_paced(48000, 33333, 50000, 4000, RF_PACING_FRONT, &why) &&
           !strcmp(why, "front")); /* 8% */
    why = "-";
    assert(!rmid_fits_paced(48000, 33333, 50000, 4001, RF_PACING_FRONT, &why) && !strcmp(why, "behind"));
    why = "-";
    assert(!rmid_fits_paced(34000, 33333, 36000, 0, RF_PACING_FRONT, &why) &&
           !strcmp(why, "behind")); /* 3 ms of 36: 8.3% */
    why = "-";
    assert(rmid_fits_paced(70000, 33333, 72000, 2000, RF_PACING_FRONT, &why) &&
           !strcmp(why, "front")); /* the user's test, 14 steps a second */
    why = "-";
    assert(!rmid_fits_paced(270000, 33333, 280000, 2400, RF_PACING_FRONT, &why) &&
           !strcmp(why, "behind")); /* a stall step */
    why = "-";
    assert(rmid_fits_paced(31000, 33333, 34000, 2400, RF_PACING_EVEN, &why) && !strcmp(why, "-"));
    /* A window that is not in front: no midstep while behind under 'front'; the other pacings as they are. */
    assert(rmid_pacing_for(RF_PACING_FRONT, 1) == RF_PACING_FRONT &&
           rmid_pacing_for(RF_PACING_FRONT, 0) == RF_PACING_CLASSIC &&
           rmid_pacing_for(RF_PACING_EVEN, 0) == RF_PACING_EVEN &&
           rmid_pacing_for(RF_PACING_FRAMES, 0) == RF_PACING_FRAMES &&
           rmid_pacing_for(RF_PACING_CLASSIC, 1) == RF_PACING_CLASSIC);
    why = "-";
    assert(!rmid_fits_paced(20000, 33333, 50000, 2400, rmid_pacing_for(RF_PACING_FRONT, 0), &why) &&
           !strcmp(why, "behind"));
    why = "-";
    assert(rmid_fits_paced(31000, 33333, 34000, 2400, rmid_pacing_for(RF_PACING_FRONT, 0), &why) &&
           !strcmp(why, "-"));
    /* 'frames': drawn while behind, a stall step of 2.5 ticks apart. */
    why = "-";
    assert(rmid_fits_paced(45000, 33333, 50000, 2400, RF_PACING_FRAMES, &why) && !strcmp(why, "frames"));
    why = "-";
    assert(rmid_fits_paced(84000, 33333, 90000, 2400, RF_PACING_FRAMES, &why) && !strcmp(why, "frames"));
    why = "-";
    assert(!rmid_fits_paced(270000, 33333, 90000, 2400, RF_PACING_FRAMES, &why) && !strcmp(why, "budget"));
    assert(rmid_fits_paced(0, 0, 0, 0, RF_PACING_FRONT, &why));
    /* The place and the anchor. */
    unsigned saved_hz = gate_tick_hz;
    const int64_t s_interval = rf_interval, s_estimate = rf_estimate, s_first = rf_gap_first,
                  s_period = rmid_period, s_unit = InterlockedCompareExchange64(&rmid_unit, 0, 0);
    const uint64_t s_gap = rf_last_gap;
    const int64_t s_busy = InterlockedCompareExchange64(&rmid_busy_mean_us, 0, 0);
    const int64_t f = rf_freq(), ms = f / 1000, t0 = 1000 * f, step = f / 30;
    gate_tick_hz = 30;
    rf_interval = f / 240;
    rf_estimate = 9 * ms;
    rmid_estimate = 2 * ms;
    rmid_period = 0;
    rmid_step_start = t0;
    rf_last_gap = 0;
    InterlockedExchange64(&rmid_unit, 0);
    /* A light step (16 ms of work, a render-only frame fits after it): the middle of the step's work, not of the tick. */
    InterlockedExchange64(&rmid_busy_mean_us, 16000);
    assert(rmid_due_plan(t0 + 5 * ms) && TRSM_NEAR(rmid_due, t0 + 8 * ms) &&
           fabs(rmid_s - 8.0 * (double)ms / (double)step) < 1e-3);
    assert(rmid_due_plan(t0 + 10 * ms) && rmid_due == t0 + 12 * ms); /* ready later: as soon as it is */
    assert(!rmid_due_plan(t0 + 13 * ms)); /* too close to the step's end: none */
    /* The gap before this step had render-only frames: the picture it continues was shown by the first of them. */
    rf_last_gap = 2;
    rf_gap_first = t0 - 20 * ms;
    assert(rmid_due_plan(t0 + 5 * ms) && TRSM_NEAR(rmid_due, t0 + 8 * ms) &&
           fabs(rmid_s - 28.0 * (double)ms / (double)step) < 1e-3);
    rf_gap_first = t0 - 30 * ms;
    assert(rmid_due_plan(t0 + 5 * ms) && rmid_s == 1.0);
    rf_gap_first = t0 - 70 * ms;
    assert(rmid_due_plan(t0 + 5 * ms) &&
           fabs(rmid_s - 8.0 * (double)ms / (double)step) < 1e-3); /* a stale one: the FrameTick */
    rf_last_gap = 0;
    rf_gap_first = t0 - 20 * ms;
    assert(rmid_due_plan(t0 + 5 * ms) && fabs(rmid_s - 8.0 * (double)ms / (double)step) < 1e-3);
    /* A busy step (no room for a render-only frame): half the tick, as before; steps slower than the tick: half their period. */
    InterlockedExchange64(&rmid_busy_mean_us, 30000);
    assert(rmid_due_plan(t0 + 12 * ms) && rmid_due == t0 + step / 2 && fabs(rmid_s - 0.5) < 1e-4);
    rmid_period = 60 * ms;
    InterlockedExchange64(&rmid_unit, 60 * ms);
    InterlockedExchange64(&rmid_busy_mean_us, 58000);
    assert(rmid_due_plan(t0 + 12 * ms) && rmid_due == t0 + 30 * ms && fabs(rmid_s - 0.5) < 1e-4);
    /* ...and on a PC that waits for the others there (20 ms of work a step, late frames after it): the middle of its work,
     * counted from the previous gap's first frame over the period (40 ms before this FrameTick: older than two ticks). */
    InterlockedExchange64(&rmid_busy_mean_us, 20000);
    rf_last_gap = 3;
    rf_gap_first = t0 - 40 * ms;
    assert(rmid_due_plan(t0 + 5 * ms) && TRSM_NEAR(rmid_due, t0 + 10 * ms) &&
           fabs(rmid_s - 50.0 / 60.0) < 1e-3);
    InterlockedExchange64(&rmid_unit, 0);
    /* 'classic': half the tick from the FrameTick whatever the gap. */
    rmid_period = 0;
    InterlockedExchange64(&rmid_busy_mean_us, 16000);
    rf_last_gap = 2;
    rf_gap_first = t0 - 20 * ms;
    rf_pacing = RF_PACING_CLASSIC;
    assert(rmid_due_plan(t0 + 5 * ms) && rmid_due == t0 + step / 2 && fabs(rmid_s - 0.5) < 1e-4);
    rf_pacing = RF_PACING_EVEN;
    InterlockedExchange64(&rmid_busy_mean_us, s_busy);
    InterlockedExchange64(&rmid_unit, s_unit);
    rmid_period = s_period;
    rf_last_gap = s_gap;
    rf_gap_first = s_first;
    rf_interval = s_interval;
    rf_estimate = s_estimate;
    gate_tick_hz = saved_hz;
    rmid_step_start = rmid_estimate = rmid_due = 0;
}
static void test_render_smooth(void) {
    test_rsm_pacing();
    test_rsm_midstep();
    test_rsm_flow(1);
    test_rsm_flow(0);
    puts("render smooth: the frame cap (X4's limit, the display, the background), late spacing, a render-only frame's presentation, "
         "the midstep's rule, place and anchor with the pacing; per-object shares of a step per frame on fake engine memory through "
         "the render wrapper (moved by a display layer, not moved, still frames, the camera, clock stalls, status parts, reads only) PASS");
}
