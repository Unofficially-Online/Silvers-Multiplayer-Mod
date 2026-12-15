/* Mass traffic, part: the gate tick's join of both passes, the hot join's quiet window, the stride. */

/* A hot join's quiet traffic: from T-MT_QUIET_BEFORE to T+MT_QUIET_AFTER every client holds the traffic
 * pass and Zone::Move switches its networks off, so the join save holds no traffic members.
 * Present clients set the window at the save tick (gate.traffic_quiet_at), the joiner at its admission. */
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
/* Both passes of tick joined (traffic, then region, unless region_joined), then the next frame's holds;
 * parked: the MoveWorker was parked when the join began. The frame join's tail, and the nowait collection's
 * whole work. */
static int mt_collect(uint64_t tick, unsigned timeout_ms, int parked, int own, int region_joined) {
    if (!mt_join_pass(&mt_traffic, tick, timeout_ms, parked) ||
        (!region_joined && !mt_join_pass(&mt_region, tick, mt_region.timeout_ms, parked))) {
        return 0;
    }
    /* The next frame ends at tick+1: hold its kicks unless that tick is on the stride. */
    const unsigned stride = mt_stride_now();
    if (stride > 1 && parked && (tick + 1) % stride) {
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
/* X4MP_TRAFFIC_NOWAIT=1: note tick for the collection at the next step's path release instead of waiting
 * now. Only the gate's own frame join (not a load frame, not a hot join's passes), synced traffic, outside a
 * join's quiet window. */
static int mt_defer_ok(uint64_t tick) {
    return mt_nowait == 1 && mt_late_frame && tick && tick == stats.issued && mt_traffic.mode == MT_SYNC &&
           !mt_quiet(tick) && !mt_quiet(tick + 1);
}
static int mt_defer(uint64_t tick, unsigned timeout_ms) {
    if (!mt_defer_ok(tick)) {
        return 0;
    }
    mt_late_timeout = timeout_ms;
    InterlockedExchange(&mt_late_running, 1);
    InterlockedExchange64(&mt_late_tick, (LONG64)tick);
    ++mt_late_defers;
    return 1;
}
/* The end of the next step's path release (stopping 0), or the stop (stopping 1): the deferred join collected
 * once. */
static void mt_late_finish(int stopping) {
    if (!mt_late_pending()) {
        return;
    }
    const uint64_t tick = (uint64_t)InterlockedExchange64(&mt_late_tick, 0);
    if (!tick) {
        return;
    }
    const int joined = mt_collect(tick, mt_late_timeout, 1, 1, 1); /* region joined at the frame join */
    InterlockedExchange(&mt_late_running, 0);
    if (joined && !stopping) {
        if (stats.issued == tick + 1) {
            ++mt_late_joins;
        } else {
            ++mt_late_bad;
            mt_fail("traffic_boundary");
        }
    }
}
/* Gate tick, main thread (MoveWorker joined, before FrameTick). 0 fails closed. */
static int mt_join(uint64_t tick, unsigned timeout_ms) {
    if (mt_join_watch) {
        mt_join_watch(tick);
    }
    if (!InterlockedCompareExchange(&mt_active, 0, 0)) {
        return 1;
    }
    /* A nowait collection still pending at a join: the step's path release did not run (fail closed). */
    if (mt_late_pending()) {
        return mt_fail("traffic_boundary");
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
    /* X4MP_TRAFFIC_NOWAIT=1: only the traffic pass is collected at the next step's path release
     * (mt_late_finish). The region pass is joined here, MoveWorker parked, as region 'sync'
     * (determinism/navigation/tempzone_order.h) requires: it makes region cell tempzones (RegionManager::Run,
     * tempzone create=1). Left running across the next frame it made 18 of them on one client only, while the
     * pathing pass ran (u2r20, rrbf20d, 15 Dec: TEMPZONE_ORDER other_made 18 / other_in_pass 18 against
     * 0 / 0; the rid part apart from step 476, the zones' AddTempZoneEvent work on that client's
     * MoveWorker). */
    if (own && mt_defer_ok(tick)) {
        if (!mt_join_pass(&mt_region, tick, mt_region.timeout_ms, parked)) {
            return 0;
        }
        mt_defer(tick, timeout_ms);
        return 1;
    }
    return mt_collect(tick, timeout_ms, parked, own, 0);
}
/* The gate's own frame join (core/gate/tick_body.h): the only join a nowait collection may defer. */
static int mt_join_frame(uint64_t tick, unsigned timeout_ms, unsigned char loading) {
    mt_late_frame = !loading;
    const int ok = mt_join(tick, timeout_ms);
    mt_late_frame = 0;
    return ok;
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
