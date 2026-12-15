/* Synthetic capture for the first player, two guests and the last slot. */
static void tflook_send(unsigned id, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    if (!pflook_note(id, bits)) {
        pstk_record_event(PSTK_RANGE, id, bits);
    }
}
static float tflook_value(unsigned i) {
    float f;
    memcpy(&f, &pstk_build.events[i].value, 4);
    return f;
}
static void tflook_count(void) {
    assert(pflook_arm(0, 0) && !strcmp(pflook.stage, "count"));
    memset(&pstk_build, 0, sizeof(pstk_build));
    tflook_send(7, 1.5f);
    tflook_send(7, 2.0f);
    tflook_send(7, -0.5f);
    assert(pstk_build.count == 3 && tflook_value(2) == -0.5f && pflook.appended == 3 && !pflook.merged);
    pflook_close();
    assert(pflook.steps == 1 && pflook.hist[0][2] == 1 && !pflook.hist[1][0]);
    assert(pflook.absolute[0] == 3.0 && pflook.dropped[0] == 3.5);
    assert(pflook.total[0] == 3.0 && !pflook.samples[0]);
    tflook_send(8, 0.0f);
    pflook_close();
    assert(pflook.hist[1][0] == 1 && pflook.steps == 2);
    for (unsigned i = 0; i < 6; ++i) {
        tflook_send(7, 0.1f);
    }
    pflook_close();
    assert(pflook.hist[0][4] == 1);
    tflook_send(7, 1.0f);
    tflook_send(7, 0.0f);
    pflook_close();
    assert(pflook.zero_last[0] == 1);
}
static void tflook_sum(void) {
    assert(pflook_arm(1, 0) && !strcmp(pflook.stage, "sum") && !pflook.steps && pflook.total[0] == 0.0);
    memset(&pstk_build, 0, sizeof(pstk_build));
    tflook_send(7, 1.5f);
    tflook_send(8, 0.25f);
    tflook_send(7, 2.0f);
    tflook_send(8, -0.75f);
    assert(pstk_build.count == 2 && tflook_value(0) == 3.5f && tflook_value(1) == -0.5f);
    assert(pflook.merged == 2 && pflook.appended == 2);
    pstk_record_event(PSTK_SPACE, PFOOT_CONTEXT, 1);
    tflook_send(7, -0.5f);
    assert(pstk_build.count == 4 && tflook_value(3) == -0.5f && tflook_value(0) == 3.5f);
    tflook_send(7, 3e38f);
    tflook_send(7, 3e38f);
    assert(pstk_build.count == 5 && pflook.nonfinite == 1);
    pflook_close();
    assert(pflook.steps == 1 && pflook.hist[0][4] == 1 && pflook.hist[1][1] == 1);
    assert(pflook.dropped[1] == 0.25);
    char out[1024];
    assert(pflook_status(out, sizeof(out)) > 0 && strstr(out, "mode=sum steps=1 hist=0/0/0/0/1,0/1/0/0/0"));
    assert(strstr(out, "merged=3"));
    assert(pflook_arm(1, 1) && !pflook_arm(0, 1));
}
static void tflook_now(void) {
    double look[2];
    assert(!pflook_pending(look) && look[0] == 0.0 && !pflook_now());
    assert(!pflook_arm(2, 0) && pflook_arm(3, 0) && pflook_now());
    memset(&pstk_build, 0, sizeof(pstk_build));
    tflook_send(7, 0.5f);
    tflook_send(8, -0.25f);
    tflook_send(7, 0.25f);
    assert(pflook_pending(look) && look[0] == 0.75 && look[1] == -0.25 && pstk_build.count == 2);
    pflook_close();
    assert(pflook_pending(look) && look[0] == 0.0 && look[1] == 0.0);
    tflook_send(7, 1.0f);
    assert(pflook_pending(look) && look[0] == 1.0);
    char out[1024];
    assert(pflook_status(out, sizeof(out)) > 0 && strstr(out, "mode=now "));
    assert(pflook_arm(3, 1) && !pflook_arm(1, 1));
}
static void tflook_stopping(pflook_spread *s, const double *turn, const double *stop, LONG64 early) {
    for (unsigned i = 0; i < 5; ++i) {
        if (i) {
            pflook_begin(s, stop);
        }
        pflook_picture(s);
        for (unsigned a = 0; a < 2; ++a) {
            assert(fabs(s->left[a] - turn[a] * (4 - i) / 5) < 1e-12);
        }
    }
    assert(!s->left[0] && !s->left[1] && pflook.early > early && pflook.carried == 4);
    char row[1024];
    assert(pflook_status(row, sizeof(row)) && strstr(row, "mode=spread "));
    assert(strstr(row, " spread_pictures=9 carried=4 early=") && strstr(row, " late="));
    assert(!pflook_status(row, 32));
}
/* Spread changes presentation only. Verify identical wire bytes, late and early pictures. */
static void tflook_spread(void) {
    unsigned char sum[PSTK_BYTES_MAX], spread[PSTK_BYTES_MAX];
    unsigned length = 0;
    assert(!pflook_arm(4, 0) && !pflook_arm(7, 0));
    for (int mode = 1; mode <= 5; mode += 4) {
        assert(pflook_arm(mode, 0));
        memset(&pstk_build, 0, sizeof(pstk_build));
        tflook_send(7, 5.0f);
        pstk_record_event(PSTK_SPACE, PFOOT_CONTEXT, 1);
        tflook_send(7, 1.5f);
        tflook_send(8, -2.5f);
        tflook_send(7, 1.5f);
        tflook_send(8, 1.0f);
        if (mode == 1) {
            length = pstk_encode(&pstk_build, sum);
        } else {
            assert(pstk_encode(&pstk_build, spread) == length && !memcmp(sum, spread, length));
        }
        pflook_close();
    }
    double pending[2];
    assert(pflook_arm(5, 1) && !pflook_arm(1, 1) && !pflook_arm(3, 1) && !pflook_pending(pending));
    const double turn[2] = {tflook_value(2), tflook_value(3)}, stop[2] = {0, 0};
    assert(turn[0] == 3.0 && turn[1] == -1.5);
    pflook_spread s = {0};
    for (unsigned step = 0; step < 6; ++step) {
        pflook_begin(&s, stop);
        for (unsigned i = 0; i < 4; ++i) {
            pflook_picture(&s);
        }
    }
    pflook_begin(&s, turn);
    assert(s.expected == 4);
    const LONG64 early = pflook.early, late = pflook.late;
    double total[2] = {0, 0};
    for (unsigned i = 0; i < 6; ++i) {
        const double was[2] = {s.left[0], s.left[1]};
        pflook_picture(&s);
        for (unsigned a = 0; a < 2; ++a) {
            const double part = was[a] - s.left[a];
            assert(part == (i < 4 ? turn[a] / 4 : 0));
            total[a] += part;
        }
    }
    assert(total[0] == turn[0] && total[1] == turn[1]);
    pflook_begin(&s, turn);
    assert(pflook.late == late + 1 && s.expected == 5);
    tflook_stopping(&s, turn, stop, early);
}
static void test_foot_look(void) {
    const pstk_record saved = pstk_build;
    const unsigned saved_slot = pstk_capture_slot;
    static const unsigned slots[] = {1, 2, 3, 8};
    for (unsigned i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        pstk_capture_slot = slots[i];
        tflook_count();
        tflook_sum();
        tflook_now();
        tflook_spread();
    }
    assert(pflook_arm(0, 0));
    pstk_build = saved;
    pstk_capture_slot = saved_slot;
}
