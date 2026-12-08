/* native_gate_spline_calc_watch (diagnostics/watches/spline_calc_watch.h, on the hooks of
 * determinism/flight/spline_phase.h): the row, the sink, the status; on the executable's bytes the
 * calculator's entry armed, owned, the view keeping its pin, a foreign entry failing the tick check, restored, and the request
 * reads the hook mirrors. The hook's call into the game is not executed here. */
static char tscw_rows[4096];
static size_t tscw_length;
static void tscw_sink(const char *text, int n) {
    assert(n > 0 && tscw_length + (size_t)n < sizeof(tscw_rows));
    memcpy(tscw_rows + tscw_length, text, (size_t)n);
    tscw_length += (size_t)n;
    tscw_rows[tscw_length] = 0;
}
static void test_spline_calc_watch(void) {
    char row[320];
    int n = scw_row(row, sizeof(row), 3721, 1, 8123, 3722, 0, -1, 4242, 2, 0x000000000006f1e7ull);
    assert(n > 0 && row[n - 2] == '\r' && row[n - 1] == '\n');
    assert(strstr(
            row,
            "[X4LAN] NATIVE_GATE SPLINE_CALC tick=3721 frame=1 us=8123 tick_out=3722 frame_out=0 us_out=-1 thread=4242 index=2 key=000000000006f1e7"));
    assert(!scw_row(row, 40, 1, 0, 0, 1, 0, 0, 1, 0, 0)); /* too small: nothing */
    scw_sink = tscw_sink;
    tscw_length = 0;
    n = scw_row(row, sizeof(row), 1, 0, 5, 1, 0, 6, 7, 0, 0);
    scw_append(row, n);
    assert(scw_rows == 1 && !tscw_length);
    scw_flush();
    assert(tscw_length == (size_t)n && !scw_used);
    scw_flush();
    assert(tscw_length == (size_t)n);
    scw_sink = NULL;
    free(scw_buffer);
    scw_buffer = NULL;
    scw_used = scw_capacity = 0;
    scw_rows = 0;
    { /* the frame clock: none before a frame began */
        const LONG64 q = scw_frame_qpc, hz = scw_qpc_hz;
        scw_frame_qpc = 0;
        scw_qpc_hz = 10000000;
        assert(scw_us_since_frame() == -1);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        scw_frame_qpc = now.QuadPart;
        assert(scw_us_since_frame() >= 0);
        scw_frame_qpc = q;
        scw_qpc_hz = hz;
    }
    {
        char out[640];
        assert(scw_status(out, sizeof(out)) > 0 &&
               strstr(out, "installed=0 restored=0 stage=idle window=0:0") && strstr(out, " xform=0:0"));
    }
    { /* SPLINE_XFORM: the row */
        unsigned char m[0x40];
        for (unsigned i = 0; i < 0x40; i++) {
            m[i] = (unsigned char)i;
        }
        n = scw_xform_row(row, sizeof(row), 3722, 1, 0x6f1e7, 2, 0x2697, 0x72b, m, NULL);
        assert(n > 0 && row[n - 2] == '\r' && row[n - 1] == '\n');
        assert(strstr(
                row,
                "[X4LAN] NATIVE_GATE SPLINE_XFORM tick=3722 site=1 request=000000000006f1e7 index=2 key=0000000000002697 space=000000000000072b m=000102030405"));
        assert(strstr(row, "3c3d3e3f b=-\r\n") && !scw_xform_row(row, 100, 1, 0, 0, 0, 0, 0, m, NULL));
        unsigned char b[0x60];
        for (unsigned i = 0; i < 0x60; i++) {
            b[i] = (unsigned char)(0xa0 + i);
        }
        char big[640];
        n = scw_xform_row(big, sizeof(big), 3722, 0, 1, 0, 2, 3, m, b);
        assert(n > 0 && strstr(big, " b=a0a1a2") && strstr(big, "fdfeff\r\n"));
    }
    printf("spline calc watch: the row, the sink, the frame clock, the transform row PASS\n");
}
/* SPLINE_PHASE: the drain against queues of our own (the calculator a thread that empties them once the phase opens: the
 * routes first, then the steering path jobs, as 0x1099650 does), the hold. */
static CRITICAL_SECTION tscw_cs, tscw_steer_cs;
static uint64_t tscw_count, tscw_steer_count;
static DWORD WINAPI tscw_calculator(void *p) {
    (void)p;
    if (WaitForSingleObject(scw_phase_event, 2000) != WAIT_OBJECT_0) {
        return 1;
    }
    Sleep(5);
    EnterCriticalSection(&tscw_cs);
    tscw_count = 0;
    LeaveCriticalSection(&tscw_cs);
    Sleep(5);
    EnterCriticalSection(&tscw_steer_cs);
    tscw_steer_count = 0;
    LeaveCriticalSection(&tscw_steer_cs);
    return 0;
}
static DWORD WINAPI tscw_opener(void *p) {
    (void)p;
    Sleep(20);
    SetEvent(scw_phase_event);
    return 0;
}
static void test_spline_phase(void) {
    InitializeCriticalSection(&tscw_cs);
    InitializeCriticalSection(&tscw_steer_cs);
    CRITICAL_SECTION *lock = scw_queue_lock, *steer_lock = scw_steer_lock;
    const uint64_t *at = scw_queue_at, *steer_at = scw_steer_at;
    scw_queue_lock = &tscw_cs;
    scw_queue_at = &tscw_count;
    scw_phase_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(scw_phase_event);
    scw_steer_lock = NULL;
    scw_steer_at = NULL;
    scw_phase_on = 1;
    tscw_count = 0;
    assert(!scw_phase_drain(0) && !strcmp(scw_stage, "phase_queue") &&
           scw_failures == 1); /* the steering queue unknown: refused */
    scw_failures = 0;
    scw_stage = "idle";
    scw_steer_lock = &tscw_steer_cs;
    scw_steer_at = &tscw_steer_count;
    scw_phase_on = 0;
    tscw_count = 3;
    assert(scw_phase_drain(0) && !scw_phase_drains); /* off: nothing */
    scw_phase_on = 1;
    tscw_count = 0;
    assert(scw_phase_drain(0) && !scw_phase_drains); /* empty queues: not opened */
    tscw_count = 2;
    tscw_steer_count = 1;
    HANDLE t = CreateThread(NULL, 0, tscw_calculator, NULL, 0, NULL);
    assert(t);
    assert(scw_phase_drain(0) && scw_phase_drains == 1 && !tscw_count && !tscw_steer_count &&
           WaitForSingleObject(scw_phase_event, 0) == WAIT_TIMEOUT); /* both drained, closed again */
    WaitForSingleObject(t, 2000);
    CloseHandle(t);
    tscw_steer_count = 1;
    t = CreateThread(NULL, 0, tscw_calculator, NULL, 0, NULL);
    assert(t); /* STEER_PHASE: a job alone opens it */
    assert(scw_phase_drain(0) && scw_phase_drains == 2 && !tscw_steer_count &&
           WaitForSingleObject(scw_phase_event, 0) == WAIT_TIMEOUT);
    WaitForSingleObject(t, 2000);
    CloseHandle(t);
    scw_drain_ms = 30;
    tscw_count = 1;
    assert(!scw_phase_drain(0) && !strcmp(scw_stage, "phase_drain_timeout") &&
           scw_failures == 1); /* nobody empties it */
    assert(WaitForSingleObject(scw_phase_event, 0) == WAIT_TIMEOUT);
    scw_failures = 0;
    tscw_count = 0;
    tscw_steer_count = 1;
    assert(!scw_phase_drain(0) && !strcmp(scw_stage, "phase_drain_timeout") &&
           scw_failures == 1); /* nor a job */
    assert(WaitForSingleObject(scw_phase_event, 0) == WAIT_TIMEOUT);
    scw_failures = 0;
    tscw_steer_count = 0;
    scw_drain_ms = SCW_DRAIN_MS;
    /* the hold: open passes at once; closed waits for the phase; closed past its bound counts a failure and runs */
    SetEvent(scw_phase_event);
    scw_phase_hold(1);
    assert(!scw_phase_held);
    ResetEvent(scw_phase_event);
    t = CreateThread(NULL, 0, tscw_opener, NULL, 0, NULL);
    assert(t);
    scw_phase_hold(1);
    assert(scw_phase_held == 1 && !scw_phase_timeouts);
    WaitForSingleObject(t, 2000);
    CloseHandle(t);
    ResetEvent(scw_phase_event);
    scw_hold_ms = 10;
    scw_phase_hold(1);
    assert(scw_phase_held == 2 && scw_phase_timeouts == 1 && !scw_failures);
    scw_hold_ms = SCW_PHASE_WAIT_MS; /* counted, not a failure */
    {
        char out[640];
        assert(scw_status(out, sizeof(out)) > 0 && strstr(out, " phase=1:4:") && strstr(out, " steer=0:0"));
    } /* four drains opened: two emptied, two timed out */
    /* the test delay: refused out of range, nothing while off, one sleep and one count per job while on, off at the restore */
    assert(!scw_delay_arm(0) && !scw_delay_arm(1.5) && !scw_delay_arm(SCW_DELAY_MAX_MS + 1) &&
           !strcmp(scw_stage, "delay") && !scw_delay_ms);
    {
        ULONGLONG t0 = GetTickCount64();
        scw_delay_wait();
        assert(!scw_delayed && GetTickCount64() - t0 < 15);
        scw_delay_ms = 30;
        t0 = GetTickCount64();
        scw_delay_wait();
        assert(scw_delayed == 1 && GetTickCount64() - t0 >= 15);
        {
            char out[640];
            assert(scw_status(out, sizeof(out)) > 0 && strstr(out, " delay=30:1"));
        }
    }
    scw_restore();
    assert(!scw_phase_on &&
           WaitForSingleObject(scw_phase_event, 0) == WAIT_OBJECT_0); /* not installed: the event released */
    assert(!scw_delay_ms);
    scw_delayed = 0;
    CloseHandle(scw_phase_event);
    scw_phase_event = NULL;
    scw_queue_lock = lock;
    scw_queue_at = at;
    scw_steer_lock = steer_lock;
    scw_steer_at = steer_at;
    DeleteCriticalSection(&tscw_cs);
    DeleteCriticalSection(&tscw_steer_cs);
    scw_phase_drains = scw_phase_jobs = scw_phase_held = scw_phase_timeouts = scw_phase_max_us = 0;
    scw_failures = 0;
    scw_stage = "idle";
    printf("spline phase: the steering queue required, off, empty, both queues drained by the calculator and closed again, a steering job "
           "alone, the drain bound for either, the hold (open, opened, bound) and the restore's release PASS\n");
}
/* ROUTE_QUEUE: a deque of our own (block size 2, the offset past a block's start, wrapping in the map), the keys, the row. */
static void test_route_queue_watch(void) {
    CRITICAL_SECTION cs;
    InitializeCriticalSection(&cs);
    unsigned char jobs[5][0x80];
    memset(jobs, 0, sizeof(jobs));
    for (unsigned i = 0; i < 5; i++) {
        jobs[i][0x10] = (unsigned char)(i + 1);
        jobs[i][0x50] = (unsigned char)(0x40 + i);
    }
    void *b0[2] = {jobs[3], jobs[4]}, *b1[2] = {NULL, jobs[0]}, *b2[2] = {jobs[1], jobs[2]},
         *map[4] = {b0, b1, b2, NULL};
    uint64_t dq[4] = {(uint64_t)(uintptr_t)map, 4, 3,
                      5}; /* items at 3,4,5 (blocks 1,2), then 6,7 wrap to blocks 3 -> map[3]... */
    map[3] = b0; /* (6>>1)&3 = 3: the block holding jobs 3 and 4 */
    uint64_t count = 0, hash = 0;
    assert(scw_deque_snap(&cs, dq, 1, &count, &hash) && count == 5);
    uint64_t want = SCW_FNV_BASIS;
    void *order[5] = {jobs[0], jobs[1], jobs[2], jobs[3], jobs[4]};
    for (unsigned i = 0; i < 5; i++) {
        const uint64_t k = scw_steer_key(order[i]);
        assert(k);
        want = scw_fnv(want, &k, 8);
    }
    assert(hash == want);
    jobs[2][0x54] ^= 1;
    uint64_t other = 0;
    assert(scw_deque_snap(&cs, dq, 1, &count, &other) && other != hash);
    jobs[2][0x54] ^= 1; /* the flag is in the key */
    jobs[2][0x58] ^= 1;
    assert(scw_deque_snap(&cs, dq, 1, &count, &other) && other == hash);
    jobs[2][0x58] ^= 1; /* the result is not */
    jobs[2][0x1c] ^= 1;
    jobs[2][0x2c] ^= 1;
    assert(scw_deque_snap(&cs, dq, 1, &count, &other) && other == hash);
    jobs[2][0x1c] ^= 1;
    jobs[2][0x2c] ^= 1; /* nor the w lanes */
    jobs[2][0x24] ^= 1;
    assert(scw_deque_snap(&cs, dq, 1, &count, &other) && other != hash);
    jobs[2][0x24] ^= 1; /* the target's y is */
    {
        uint64_t swap[4] = {dq[0], dq[1], dq[2], dq[3]};
        void *t = b2[0];
        b2[0] = b2[1];
        b2[1] = t;
        assert(scw_deque_snap(&cs, swap, 1, &count, &other) && other != hash);
        t = b2[0];
        b2[0] = b2[1];
        b2[1] = t;
    } /* the order is */
    dq[3] = 0;
    assert(scw_deque_snap(&cs, dq, 1, &count, &other) && !count && other == SCW_FNV_BASIS);
    dq[3] = 5;
    dq[1] = 3;
    assert(!scw_deque_snap(&cs, dq, 1, &count, &other));
    dq[1] = 4; /* a map size no power of two: refused */
    {
        uint64_t none[4] = {0, 0, 0, 0};
        assert(scw_deque_snap(&cs, none, 1, &count, &other) && !count &&
               other == SCW_FNV_BASIS); /* empty, never allocated */
        none[3] = 1;
        assert(!scw_deque_snap(&cs, none, 1, &count, &other));
    } /* an item without a map: refused */
    assert(!scw_deque_snap(&cs, NULL, 1, &count, &other) && !scw_deque_snap(NULL, dq, 1, &count, &other));
    { /* routes: +0x28 runtime (unmapped: portable 0) and +0x70 index */
        unsigned char r[2][0x80];
        memset(r, 0, sizeof(r));
        r[0][0x70] = 1;
        r[1][0x70] = 2;
        assert(scw_route_key(r[0]) && scw_route_key(r[0]) != scw_route_key(r[1]) && !scw_route_key(NULL));
    }
    { /* the key list: the first keys' low 32 bits in order */
        char list[9 * SCW_LIST_KEYS + 2];
        uint64_t c = 0, h = 0;
        assert(scw_deque_snap_list(&cs, dq, 1, &c, &h, list) && c == 5 && h == hash);
        char want_list[64];
        snprintf(want_list, sizeof(want_list), "%08x,%08x", (unsigned)(scw_steer_key(jobs[0]) & 0xffffffffu),
                 (unsigned)(scw_steer_key(jobs[1]) & 0xffffffffu));
        assert(!strncmp(list, want_list, 17) && strlen(list) == 5 * 9 - 1);
        dq[3] = 0;
        assert(scw_deque_snap_list(&cs, dq, 1, &c, &h, list) && !strcmp(list, "-"));
        dq[3] = 5;
    }
    char row[1000];
    int n = rqw_row(row, sizeof(row), 2580, 1, 3, 20, 2, 0x1111, 0x2222, 3, 20, 0x3333, 0, 0, 1200, 345000,
                    600, 40000, 346500, "0000abcd", "-");
    assert(n > 0 && row[n - 2] == '\r' && row[n - 1] == '\n');
    assert(strstr(
            row,
            "[X4LAN] NATIVE_GATE ROUTE_QUEUE tick=2580 point=1 routes=3 steer=20 parked=2 rh=0000000000001111 sh=0000000000002222 "
            "ran=3:20 xh=0000000000003333 left=0:0 us=1200:345000 max=600:40000 drain_us=346500 rk=0000abcd sk=-\r\n"));
    assert(!rqw_row(row, 60, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, NULL, NULL));
    n = rqw_job_row(row, sizeof(row), 2580, 1, 1, 0xabc, 15000, 1234.5, 40);
    assert(n > 0 && row[n - 2] == '\r' && row[n - 1] == '\n');
    assert(strstr(
            row,
            "[X4LAN] NATIVE_GATE ROUTE_JOB tick=2580 point=1 kind=1 key=0000000000000abc us=15000 distance=1234.5 radius=40"));
    n = rqw_job_row(row, sizeof(row), 2581, 9, 0, 0xdef, 300, 0, 0);
    assert(n > 0 && strstr(row, "ROUTE_JOB tick=2581 point=9 kind=0 key=0000000000000def us=300\r\n"));
    { /* the shape: |b - a| and the radius */
        unsigned char j[0x80];
        memset(j, 0, sizeof(j));
        float a[3] = {1, 2, 3}, b[3] = {4, 6, 3}, r = 25;
        memcpy(j + 0x10, a, 12);
        memcpy(j + 0x20, b, 12);
        memcpy(j + 0x50, &r, 4);
        double d = 0, rr = 0;
        assert(scw_steer_shape(j, &d, &rr) && d == 5.0 && rr == 25.0 && !scw_steer_shape(NULL, &d, &rr));
    }
    /* the job accounting: counts, sums, maxima, the order hash by kind and key */
    scw_d_route_n = scw_d_steer_n = scw_d_route_us = scw_d_steer_us = scw_d_route_max = scw_d_steer_max = 0;
    scw_d_xh = SCW_FNV_BASIS;
    const LONG64 rs = scw_route_us_sum, ss = scw_steer_us_sum;
    scw_job_done(0, 7, 100);
    scw_job_done(1, 8, 300);
    scw_job_done(1, 9, 200);
    scw_job_done(1, 9, -5);
    assert(scw_d_route_n == 1 && scw_d_steer_n == 3 && scw_d_route_us == 100 && scw_d_steer_us == 500 &&
           scw_d_route_max == 100 && scw_d_steer_max == 300);
    assert(scw_route_us_sum == rs + 100 && scw_steer_us_sum == ss + 500 && scw_steer_us_max >= 300);
    const uint64_t a = scw_d_xh;
    scw_d_xh = SCW_FNV_BASIS;
    scw_job_done(1, 8, 1);
    scw_job_done(0, 7, 1);
    scw_job_done(1, 9, 1);
    scw_job_done(1, 9, 1);
    assert(scw_d_xh != a); /* order */
    scw_d_route_n = scw_d_steer_n = scw_d_route_us = scw_d_steer_us = scw_d_route_max = scw_d_steer_max = 0;
    scw_route_us_sum = scw_steer_us_sum = scw_route_us_max = scw_steer_us_max = 0;
    /* the window: refused without the phase, out of range; repeatable */
    assert(!rqw_arm(0, 5) && !strcmp(scw_stage, "rqw_window") && !rqw_arm(5, 4));
    assert(!rqw_arm(1, 100) && !strcmp(scw_stage, "rqw_phase") && !rqw_to);
    scw_stage = "idle";
    DeleteCriticalSection(&cs);
    printf("route queue watch: the deque walked in order (offset, blocks, wrap), keys by inputs and order, refusals, the row, the job "
           "accounting, the window's refusals PASS\n");
}
static void test_spline_calc_watch_native_image(const char *path) {
    unsigned char *prior = image, *saved = scw_page;
    image = test_pmath_map(path);
    scw_page = NULL;
    assert(scw_pins() && scw_state() == 0 && !memcmp(X4P(SCW_ENTRY), scw_original, 7));
    X4P(SCW_ENTRY + 0x80)[0] ^= 1;
    assert(!scw_pins());
    X4P(SCW_ENTRY + 0x80)[0] ^= 1;
    /* STEER_PHASE: the steering path job's entry (the same seven bytes) and the loop's steering part pinned, tamper refused */
    assert(!memcmp(X4P(SCW_STEER_ENTRY), scw_original, 7) && scw_steer_loop_pins() &&
           scw_entry_state(1) == 0);
    X4P(SCW_STEER_ENTRY + 0x80)[0] ^= 1;
    assert(!scw_pins());
    X4P(SCW_STEER_ENTRY + 0x80)[0] ^= 1;
    X4P(0x109985c)[0] ^= 1;
    assert(!scw_steer_loop_pins() && !scw_pins());
    X4P(0x109985c)[0] ^= 1;
    X4P(0x109986e)[0] ^= 1;
    assert(!scw_steer_loop_pins());
    X4P(0x109986e)[0] ^= 1;
    assert(scw_pins());
    /* the calculator's two transform calls: E8 to 0x3dde10 (tamper refused) */
    assert(scw_xform_pins() && scw_xform_state(0) == 0 && scw_xform_state(1) == 0);
    X4P(0xec13dc)[0] ^= 1;
    assert(!scw_xform_pins() && scw_xform_state(0) < 0);
    X4P(0xec13dc)[0] ^= 1;
    /* the request reads the hook mirrors: rsi is the request (mov rsi,rcx), its +0x70 index and +0x28 runtime ID */
    assert(!memcmp(X4P(0xec0d12), "\x48\x8b\xf1", 3) && !memcmp(X4P(0xec0d91), "\x44\x8b\x7e\x70", 4) &&
           !memcmp(X4P(0xec0d9a), "\x48\x8b\x7e\x28", 4));
    const uint32_t sa = stats.active;
    const uint64_t si = stats.issued;
    const DWORD su = ui_thread;
    const int sb = boot_mode;
    stats.active = 1;
    stats.issued = 0;
    ui_thread = GetCurrentThreadId();
    boot_mode = 0;
    assert(!scw_arm(0, 3) && !strcmp(scw_stage, "window"));
    stats.issued = 4;
    assert(!scw_arm(3700, 3800) && !strcmp(scw_stage, "state"));
    stats.issued = 0;
    assert(scw_arm(3700, 3800) && scw_installed && scw_state() == 1 && scw_owned() && scw_check() &&
           !strcmp(scw_stage, "armed"));
    assert(scw_xform_on && scw_xform_state(0) == 1 && scw_xform_state(1) == 1 &&
           scw_xform_pins()); /* patched; the view keeps the pins */
    for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
        unsigned char viewed[7], raw[5];
        int32_t a, b;
        assert(read_local(X4P(scw_xform_sites[i]) - 1, viewed, 7));
        memcpy(raw, X4P(scw_xform_sites[i]), 5);
        memcpy(&a, viewed + 2, 4);
        memcpy(&b, raw + 1, 4);
        assert(viewed[1] == 0xe8 && a == scw_xform_rel(i, X4P(SCW_XFORM_FN)) &&
               b == scw_xform_rel(i, scw_page + SCW_XFORM_STUB + 0x20u * i));
    }
    assert(scw_arm(3700, 3800) && !scw_arm(3700, 3801) && scw_installed &&
           scw_to == 3800); /* the setup's repeat: the same window only */
    assert(scw_loop_pins() && scw_phase_arm() && scw_phase_on && scw_phase_event && scw_phase_arm() &&
           scw_installed); /* the phase shares the entry */
    {
        char out[640];
        assert(scw_status(out, sizeof(out)) > 0 && strstr(out, " phase=1:0:0:0:0:0"));
    }
    assert(scw_pins() && X4P(SCW_ENTRY)[0] == 0xe9 && X4P(SCW_ENTRY + 5)[0] == 0xcc &&
           X4P(SCW_ENTRY + 6)[0] == 0xcc); /* the view keeps the pin */
    {
        unsigned char viewed[9];
        assert(read_local(X4P(SCW_ENTRY) - 1, viewed, 9) && !memcmp(viewed + 1, scw_original, 7));
    }
    {
        char out[640];
        assert(scw_status(out, sizeof(out)) > 0 &&
               strstr(out, "installed=1 restored=0 stage=armed window=3700:3800"));
    }
    {
        unsigned char ours[7];
        memcpy(ours, X4P(SCW_ENTRY), 7);
        unsigned char other[7] = {0xe9, 1, 0, 0, 0, 0xcc, 0xcc};
        assert(view_cas_bytes(SCW_ENTRY, ours, other, 7) && !scw_owned() && !scw_check() &&
               !strcmp(scw_stage, "site_changed"));
        assert(view_cas_bytes(SCW_ENTRY, other, ours, 7) && scw_owned() && !scw_check());
        scw_failures = 0;
        assert(scw_check());
    }
    { /* both entries ours: the steering one jumps to its stub, its trampoline replays the seven bytes and resumes at 0xecc6f7 */
        int32_t rel;
        memcpy(&rel, X4P(SCW_STEER_ENTRY) + 1, 4);
        assert(scw_entry_state(0) == 1 && scw_entry_state(1) == 1 && X4P(SCW_STEER_ENTRY)[0] == 0xe9 &&
               X4P(SCW_STEER_ENTRY + 5)[0] == 0xcc &&
               X4P(SCW_STEER_ENTRY) + 5 + rel == scw_page + SCW_STEER_STUB &&
               !memcmp(scw_page + SCW_STEER_TRAMP, scw_original, 7));
        void *stub, *resume;
        memcpy(&stub, scw_page + SCW_STEER_STUB + 6, 8);
        memcpy(&resume, scw_page + SCW_STEER_TRAMP + 7 + 6, 8);
        assert(stub == (void *)scw_steer_hook && resume == (void *)(X4P(SCW_STEER_RESUME)));
        unsigned char viewed[9];
        assert(read_local(X4P(SCW_STEER_ENTRY) - 1, viewed, 9) && !memcmp(viewed + 1, scw_original, 7));
        unsigned char ours[7];
        memcpy(ours, X4P(SCW_STEER_ENTRY), 7);
        unsigned char other[7] = {0xe9, 2, 0, 0, 0, 0xcc, 0xcc};
        assert(view_cas_bytes(SCW_STEER_ENTRY, ours, other, 7) && scw_state() == -1 && !scw_owned() &&
               !scw_check() && !strcmp(scw_stage, "site_changed"));
        assert(view_cas_bytes(SCW_STEER_ENTRY, other, ours, 7) && scw_owned());
        scw_failures = 0;
        assert(scw_check());
    }
    scw_restore();
    assert(!scw_installed && scw_restored && scw_state() == 0 && !strcmp(scw_stage, "restored") && !scw_any &&
           scw_pins() && !scw_phase_on);
    assert(!scw_xform_on && scw_xform_state(0) == 0 && scw_xform_state(1) == 0 && scw_xform_pins());
    assert(scw_entry_state(1) == 0 &&
           !memcmp(X4P(SCW_STEER_ENTRY), scw_original, 7)); /* the steering entry restored too */
    CloseHandle(scw_phase_event);
    scw_phase_event = NULL;
    scw_queue_lock = NULL;
    scw_queue_at = NULL;
    scw_steer_lock = NULL;
    scw_steer_at = NULL;
    stats.active = sa;
    stats.issued = si;
    ui_thread = su;
    boot_mode = sb;
    VirtualFree(scw_page, 0, MEM_RELEASE);
    scw_page = saved;
    scw_restored = 0;
    scw_stage = "idle";
    scw_from = scw_to = 0;
    scw_calls = scw_in_frame_calls = scw_rows = scw_dropped = scw_failures = 0;
    scw_xform_rows = 0;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("spline calc watch native image: the calculator 0xec0cb0 and the steering path job 0xecc6f0 pinned with their loop parts "
           "(tamper refused), the request reads, window/state refusals, both entries armed/owned (the view keeps the pins), a foreign "
           "entry fails the tick check, restored; the transform sites pinned, patched, hidden by the view, restored PASS\n");
}
