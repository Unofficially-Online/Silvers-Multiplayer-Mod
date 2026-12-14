//! The phase point on the main thread (0 before the pathing pass's release, 1 after its join): the calculator runs
//! until both its queues are empty, the drain timed and rowed when the route queue watch's window is open (C:
//! scw_phase_drain).
use core::ffi::CStr;

use x4::os::performance_counter;
use x4::{CText, Ordering};

use super::c_api::{self, QueueSnapshot};
use super::queue_read::read_queued;
use super::state::STATE;
use super::types::{DRAIN_ROW, FNV_BASIS, POINT_NONE};

/// A failure: the stage named, the failure counted (the next tick check stops the gate); false.
fn fail(why: &'static CStr) -> bool {
    STATE.watch.stage.set(CText::of(why));
    STATE.watch.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// The drain's counts back to zero before it opens the phase (C's chained assignment, right to left).
fn zero_drain() {
    let d = &STATE.drain;
    for count in [&d.steer_max, &d.route_max, &d.steer_us, &d.route_us, &d.steer_n, &d.route_n] {
        count.store(0, Ordering::SeqCst);
    }
    d.xh.set(FNV_BASIS);
}

/// Route and steering jobs run since arming (interlocked reads).
fn jobs_run() -> i64 {
    STATE.watch.calls.load(Ordering::SeqCst) + STATE.phase.steer_calls.load(Ordering::SeqCst)
}

/// Drain at phase `point`: true when both queues emptied (or nothing to do), false (stop) when a queue was
/// unreadable or the drain passed its bound.
pub fn apply_drain(point: u32) -> bool {
    let Some(event) = STATE.phase.event.get().filter(|_| c_api::phase_on() != 0) else {
        return true;
    };
    let Some(count) = read_queued() else {
        return fail(c"phase_queue");
    };
    if count == 0 {
        return true;
    }
    let t0 = performance_counter();
    let tick = c_api::stats_issued();
    let w = &STATE.watch;
    let watch = w.rqw_to.get() != 0 && tick >= w.rqw_from.get() && tick <= w.rqw_to.get();
    let mut before = QueueSnapshot::default();
    let mut parked = 0;
    if watch {
        parked = w.parked.load(Ordering::SeqCst);
        if !c_api::snap_listed(false, &mut before.routes) || !c_api::snap_listed(true, &mut before.steer) {
            return fail(c"queue_snap");
        }
    }
    zero_drain();
    let jobs_before = jobs_run();
    STATE.phase.drains.fetch_add(1, Ordering::SeqCst);
    w.point.store(point as i32, Ordering::SeqCst);
    event.set();
    let start = x4::net::tick_count_ms() as u32;
    loop {
        let Some(count) = read_queued() else {
            event.reset();
            return fail(c"phase_queue");
        };
        if count == 0 {
            break;
        }
        if (x4::net::tick_count_ms() as u32).wrapping_sub(start) > STATE.phase.drain_ms.get() {
            event.reset();
            return fail(c"phase_drain_timeout");
        }
        c_api::switch_to_thread();
    }
    event.reset();
    w.point.store(POINT_NONE, Ordering::SeqCst);
    let t1 = performance_counter();
    STATE.phase.jobs.fetch_add(jobs_run() - jobs_before, Ordering::SeqCst);
    let hz = STATE.qpc_hz.get();
    let us = if hz != 0 { (t1 - t0) * 1_000_000 / hz } else { 0 };
    if us > STATE.phase.max_us.load(Ordering::SeqCst) {
        STATE.phase.max_us.store(us, Ordering::SeqCst);
    }
    if watch {
        let left_routes = c_api::snap(false);
        let left_steer = c_api::snap(true);
        let mut row = [0u8; DRAIN_ROW];
        let n = c_api::drain_row(&mut row, tick, point, parked, &before, (left_routes, left_steer), us);
        if n != 0 {
            c_api::append(&row, n);
            w.rqw_rows.fetch_add(1, Ordering::SeqCst);
        } else {
            w.dropped.fetch_add(1, Ordering::SeqCst);
        }
    }
    true
}
