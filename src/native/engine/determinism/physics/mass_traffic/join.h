/* Mass traffic, part: the gate tick's join of both passes, the hot join's quiet window, the stride. */

/* diagnostic (determinism/attention/traffic_rows.h): a watched traffic object after the join */
static void (*mt_join_watch)(uint64_t tick);
/* A hot join's quiet traffic: from T-MT_QUIET_BEFORE to T+MT_QUIET_AFTER every client holds the traffic
 * pass and Zone::Move switches its networks off, so the join save holds no traffic members.
 * Present clients set the window at the save tick (gate.traffic_quiet_at), the joiner at its admission. */
#define MT_QUIET_BEFORE 6u
#define MT_QUIET_AFTER 2u
static uint64_t mt_quiet_from, mt_quiet_to, mt_quiet_holds;
static int mt_quiet(uint64_t tick) {
    return mt_quiet_to && tick >= mt_quiet_from && tick <= mt_quiet_to;
}
static int mt_quiet_at(uint64_t T, uint64_t now) {
    if (!T || T < now) {
        return 0;
    }
    uint64_t from = T > MT_QUIET_BEFORE ? T - MT_QUIET_BEFORE : 1u;
    if (from <= now) {
        from = now + 1;
    }
    if (mt_quiet_to && mt_quiet_to + 1 >= from && T + MT_QUIET_AFTER <= mt_quiet_to) {
        return 1; /* already covered */
    }
    mt_quiet_from = from;
    mt_quiet_to = T + MT_QUIET_AFTER;
    return 1;
}
/* Gate tick, main thread (MoveWorker joined, before FrameTick). 0 fails closed. */
static int mt_join(uint64_t tick, unsigned timeout_ms) {
    if (mt_join_watch) {
        mt_join_watch(tick);
    }
    if (!InterlockedCompareExchange(&mt_active, 0, 0)) {
        return 1;
    }
    int need = (mt_traffic.mode == MT_SYNC && mt_task(&mt_traffic)) ||
               (mt_region.mode == MT_SYNC && mt_task(&mt_region));
    ULONGLONG started = GetTickCount64();
    /* A synced pass is joined only after the MoveWorker has passed its kick, back in its frame-start wait. */
    while (need && !mt_worker_parked()) {
        if (GetTickCount64() - started >= timeout_ms) {
            return mt_fail("worker");
        }
        SwitchToThread();
    }
    int parked = mt_worker_parked();
    const int own = mt_region_own && parked && mt_region.mode == MT_SYNC;
    /* region_pass_start: this tick's region pass starts here; one not due stays held. */
    if (own) {
        mt_region_start(tick);
    }
    /* A held frame had no pass: the bytes back, and the joins below find them idle. */
    if (mt_unhold(&mt_traffic) + mt_unhold(&mt_region)) {
        ++mt_stride_skips;
    }
    if (!mt_join_pass(&mt_traffic, tick, timeout_ms, parked) ||
        !mt_join_pass(&mt_region, tick, mt_region.timeout_ms, parked)) {
        return 0;
    }
    /* The next frame ends at tick+1: hold its kicks unless that tick is on the stride. */
    if (mt_stride > 1 && parked && (tick + 1) % mt_stride) {
        mt_hold(&mt_traffic);
        mt_hold(&mt_region);
    }
    /* region_pass_start: the region byte held in every frame; the next join starts the pass. */
    if (own && !mt_region.held) {
        mt_hold(&mt_region);
        mt_region_own_only = mt_region.held;
    }
    /* ... and the traffic kick of a frame in a join's quiet window (mt_quiet_at). */
    if (parked && mt_quiet(tick + 1) && !mt_traffic.held) {
        mt_hold(&mt_traffic);
        ++mt_quiet_holds;
    }
    return 1;
}
/* Before the first admitted frame, after the passes' modes. */
static int mt_stride_arm(unsigned n) {
    int synced = mt_traffic.mode == MT_SYNC || mt_region.mode == MT_SYNC;
    if (mt_stride != 1 || stats.issued) {
        return n == mt_stride && synced;
    }
    if (!n || n > MT_STRIDE_MAX || !synced || !stats.active || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    mt_stride = n;
    return 1;
}
