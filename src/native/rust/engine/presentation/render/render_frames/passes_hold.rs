//! The synced passes beside a gap: a pass running now, the holds (the MoveWorker parked in its frame-start
//! wait, passes joined) and their release (C's rf_pass_running, rf_hold, rf_release_holds).
use x4::thread::yield_now;
use x4::{CText, net};

use super::c_api::{self, Pass};
use super::failure_note::fail;
use super::state::STATE;
use super::types::PARK_MS;

/// A synced pass that runs right now (not held, its ready byte 0): no extra frame starts beside one.
pub fn running() -> bool {
    // A frame may ask live objects for transforms X4 caches without a lock, and the display layers swap pose
    // blocks the passes read.
    [Pass::TRAFFIC, Pass::REGION].into_iter().any(|p| c_api::pass_runs(p) != 0)
}

/// Holds each synced pass that has a task and is not held yet: traffic, then region.
pub fn hold() {
    if c_api::pass_holdable(Pass::TRAFFIC) != 0 {
        c_api::pass_hold(Pass::TRAFFIC);
        STATE.held_traffic.set(1);
        STATE.holds.bump();
    }
    if c_api::pass_holdable(Pass::REGION) != 0 {
        c_api::pass_hold(Pass::REGION);
        STATE.held_region.set(1);
        STATE.holds.bump();
    }
}

/// Releases our holds; with `wait`, first the MoveWorker parked (the last render-only frame's tail kicks found
/// the bytes at 0), at most PARK_MS. False (a failure noted) when it did not park.
pub fn release(wait: bool) -> bool {
    if STATE.held_traffic.get() == 0 && STATE.held_region.get() == 0 {
        return true;
    }
    if wait {
        let started = net::tick_count_ms();
        while c_api::worker_parked() == 0 {
            if net::tick_count_ms().wrapping_sub(started) >= PARK_MS {
                return fail(CText::of(c"worker_park"));
            }
            yield_now();
        }
    }
    if STATE.held_traffic.get() != 0 {
        c_api::pass_unhold(Pass::TRAFFIC);
        STATE.held_traffic.set(0);
    }
    if STATE.held_region.get() != 0 {
        c_api::pass_unhold(Pass::REGION);
        STATE.held_region.set(0);
    }
    true
}
