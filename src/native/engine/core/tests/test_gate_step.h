/* gate.c part 14: gate_original_once (FrameTick once, counted as a native call of the portable wire: claimed
 * under its lock while the gate runs, else an unpublished restoration counted as a failure) and gate_step
 * (an admitted step from the permit on: the spline phase's frame window around FrameTick, the render-only
 * start, the frame timing's sums). The gate is not active here (no pace hold, no rate switch). Each case
 * puts back what it set. */
typedef struct test_gate_step_seen test_gate_step_seen;
struct test_gate_step_seen {
    const test_gate_step_seen *frame; /* what FrameTick was given */
    unsigned char loading;
    unsigned calls;
    LONG64 returns_seen;
    LONG frame_open_seen;
    LONG64 frame_qpc_seen;
    int64_t at;
};
static test_gate_step_seen *test_gate_step_state(void) {
    static test_gate_step_seen seen;
    return &seen;
}
/* A stand-in FrameTick (X4's tick_fn; its frame is X4's opaque pointer: LPVOID). */
static void test_gate_step_original(LPVOID frame, unsigned char loading) {
    test_gate_step_seen *seen = test_gate_step_state();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    seen->frame = frame;
    seen->loading = loading;
    seen->calls++;
    seen->returns_seen = portable_native_returns;
    seen->frame_open_seen = scw_frame_open;
    seen->frame_qpc_seen = scw_frame_qpc;
    seen->at = now.QuadPart;
}
/* One gate_original_once with the wire's state; the counters' changes (calls, returns, failures). */
static void test_gate_once(unsigned configured, int phase, unsigned enabled, uint32_t active,
                           unsigned started, LONG complete, LONG64 expected_calls, LONG64 expected_returns,
                           LONG64 expected_failures) {
    test_gate_step_seen *seen = test_gate_step_state();
    portable_native_configured = configured;
    boot_phase = phase;
    portable_wire_enabled = enabled;
    stats.active = active;
    portable_wire_finish_started = started;
    portable_wire_restore_complete = complete;
    portable_wire_stage = "test";
    const LONG64 calls = portable_native_calls, returns = portable_native_returns,
                 failures = portable_native_failures;
    memset(seen, 0, sizeof(*seen));
    gate_original_once(test_gate_step_original, seen, 1);
    assert(seen->calls == 1 && seen->frame == seen && seen->loading == 1);
    assert(seen->returns_seen == returns); /* the return is counted after FrameTick */
    assert(portable_native_calls - calls == expected_calls);
    assert(portable_native_returns - returns == expected_returns);
    assert(portable_native_failures - failures == expected_failures);
    assert(!strcmp(portable_wire_stage, expected_failures ? "restoration_not_published" : "test"));
}
static void test_gate_step(void) {
    const unsigned saved_configured = portable_native_configured, saved_enabled = portable_wire_enabled,
                   saved_started = portable_wire_finish_started, saved_fps = rf_fps;
    const int saved_phase = boot_phase, saved_rate = trate_armed;
    const uint32_t saved_active = stats.active;
    const LONG saved_complete = portable_wire_restore_complete;
    const char *saved_stage = portable_wire_stage;
    const LONG64 saved_counts[3] = {portable_native_calls, portable_native_returns, portable_native_failures};
    const int64_t saved_start = rf_last_start;
    /* Not counted: the wire is not set up, or the boot is not in its last phase. */
    test_gate_once(0, 3, 1, 1, 0, 0, 0, 0, 0);
    test_gate_once(1, 2, 1, 1, 0, 0, 0, 0, 0);
    /* Claimed while the gate runs and no stop started; unclaimed: counted, a missing restoration fails. */
    test_gate_once(1, 3, 1, 1, 0, 0, 1, 1, 0);
    test_gate_once(1, 3, 1, 0, 0, 0, 1, 1, 1);
    test_gate_once(1, 3, 1, 0, 0, 1, 1, 1, 0);
    test_gate_once(1, 3, 1, 1, 1, 0, 1, 1, 1);
    test_gate_once(1, 3, 0, 0, 0, 0, 1, 1, 0);
    portable_native_configured = 0;
    stats.active = 0;
    trate_armed = 0;
    /* gate_step: FrameTick in the spline phase's frame window; the timing's sums; the render-only start. */
    for (unsigned fps = 0; fps < 2; fps++) {
        test_gate_step_seen *seen = test_gate_step_state();
        LARGE_INTEGER begin, f, end;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&begin);
        begin.QuadPart -= f.QuadPart / 10; /* the frame reached the gate 100 ms ago */
        const uint64_t frames = ft_frames, sum_wait = ft_sum_wait, sum_frame = ft_sum_frame;
        rf_fps = fps;
        rf_last_start = -5;
        memset(seen, 0, sizeof(*seen));
        gate_step(test_gate_step_original, seen, 0, begin);
        QueryPerformanceCounter(&end);
        assert(seen->calls == 1 && seen->frame == seen && seen->loading == 0);
        assert(seen->frame_open_seen == 1 && scw_frame_open == 0);
        assert(seen->frame_qpc_seen > begin.QuadPart && seen->frame_qpc_seen <= seen->at);
        assert(fps ? rf_last_start == seen->frame_qpc_seen : rf_last_start == -5);
        assert(ft_wait >= 99000 && ft_wait < 60000000);
        assert(ft_frames == frames + 1 && ft_sum_wait == sum_wait + ft_wait &&
               ft_sum_frame == sum_frame + ft_frame);
        assert(ft_last_end >= (uint64_t)seen->at && ft_last_end <= (uint64_t)end.QuadPart);
        assert(ft_frame <= (uint64_t)((end.QuadPart - seen->frame_qpc_seen) * 1000000 / f.QuadPart) + 1);
    }
    portable_native_configured = saved_configured;
    portable_wire_enabled = saved_enabled;
    portable_wire_finish_started = saved_started;
    rf_fps = saved_fps;
    boot_phase = saved_phase;
    trate_armed = saved_rate;
    stats.active = saved_active;
    portable_wire_restore_complete = saved_complete;
    portable_wire_stage = saved_stage;
    portable_native_calls = saved_counts[0];
    portable_native_returns = saved_counts[1];
    portable_native_failures = saved_counts[2];
    rf_last_start = saved_start;
}
