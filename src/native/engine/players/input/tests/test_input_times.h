/* Check the first mark of a stage, missing ticks, intervals and histogram clearing. */
static void test_input_times(void) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const int64_t ms = f.QuadPart / 1000;
    char out[640];
    memset(itime_rows, 0, sizeof(itime_rows));
    memset(itime_bins, 0, sizeof(itime_bins));
    memset(itime_counts, 0, sizeof(itime_counts));
    for (uint64_t c = 100; c < 200; c++) {
        const int64_t t = (int64_t)(c * 30) * ms;
        itime_now_override = t + 2 * ms;
        itime_mark(ITIME_MOUSE, c);
        if (c & 1) {
            itime_now_override = t + 4 * ms;
            itime_mark(ITIME_KEYS, c);
            itime_now_override = t + 5 * ms;
            itime_mark(ITIME_KEYS, c);
        }
        itime_now_override = t + 10 * ms;
        itime_mark(ITIME_CAPTURE, c);
        itime_now_override = t + 18 * ms;
        itime_mark(ITIME_SEND, c);
        itime_now_override = t + 40 * ms;
        itime_mark(ITIME_PERMIT, c);
        itime_now_override = t + 90 * ms;
        itime_mark(ITIME_PERMIT, c);
    }
    for (uint64_t c = 100; c < 200; c++) {
        itime_now_override = (int64_t)(c * 30 + 60) * ms;
        itime_start();
        itime_now_override += 3 * ms;
        itime_apply(c);
    }
    assert(itime_counts[ITIME_ALL] == 64); /* the ring holds the last 64; the others' ticks are gone */
    assert(itime_counts[ITIME_KEYS_CAPTURE] == 32 && fabs(itime_share(ITIME_KEYS_CAPTURE, 50) - 6) < 0.6 &&
           fabs(itime_share(ITIME_MOUSE_CAPTURE, 90) - 8) < 0.6);
    assert(fabs(itime_share(ITIME_PERIOD, 50) - 30) < 0.6 &&
           fabs(itime_share(ITIME_CAPTURE_SEND, 50) - 8) < 0.6 &&
           fabs(itime_share(ITIME_SEND_PERMIT, 50) - 22) < 0.6);
    assert(fabs(itime_share(ITIME_PERMIT_START, 50) - 20) < 0.6 &&
           fabs(itime_share(ITIME_START_APPLY, 50) - 3) < 0.6 && fabs(itime_share(ITIME_ALL, 50) - 53) < 0.6);
    assert(itime_status(out, sizeof(out), 9) && strstr(out, "delay=9 n=64 period=") &&
           !itime_counts[ITIME_ALL] && itime_share(ITIME_ALL, 50) < 0);
    assert(itime_status(out, sizeof(out), 9) && strstr(out, " all=-1.00/-1.00/-1.00"));
    /* Reversed intervals go in the first bin and long intervals in the last. */
    itime_span(ITIME_ALL, 50 * ms, 40 * ms);
    assert(itime_share(ITIME_ALL, 50) == 0.25);
    itime_span(ITIME_PERIOD, ms, 5000 * ms);
    assert(itime_share(ITIME_PERIOD, 50) > 199);
    /* A full bin stops counting. Even a truncated status row drains every histogram. */
    itime_bins[ITIME_ALL][0] = UINT16_MAX;
    itime_span(ITIME_ALL, 50 * ms, 40 * ms);
    assert(itime_counts[ITIME_ALL] == 1 && itime_bins[ITIME_ALL][0] == UINT16_MAX);
    assert(!itime_status(out, 5, 9) && !strcmp(out, "dela"));
    assert(!itime_counts[ITIME_PERIOD] && !itime_counts[ITIME_ALL] && !itime_bins[ITIME_ALL][0]);
    itime_apply(0);
    itime_now_override = 0;
    itime_start_at = 0;
    memset(itime_rows, 0, sizeof(itime_rows));
    memset(itime_bins, 0, sizeof(itime_bins));
    memset(itime_counts, 0, sizeof(itime_counts));
    printf("input times tests PASS\n");
}
