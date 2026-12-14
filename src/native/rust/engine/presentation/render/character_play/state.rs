//! Decisions shared by the character hooks. All counters resolve to the C unit's storage.
use core::ffi::CStr;
use x4::c::CVar;
use x4::{CText, os};

use super::c_api as c;
use super::types::{PlayRow, RING, SYNC};

/// Count an event on the worker or between steps with the worker joined.
pub fn bump(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Check the simulation thread at the point of the call.
pub fn on_worker() -> bool {
    os::thread_id() == c::worker_id()
}

/// Only admitted frames with no previous failure may perform synchronous work.
pub fn live() -> bool {
    c::installed.get() != 0
        && c::session_active() != 0
        && c::phase() == 3
        && on_worker()
        && c::failure_count() == 0
}

/// Check the mode afresh at each decision.
pub fn sync() -> bool {
    c::mode.get() == SYNC
}

/// A refusal during arming records the stage without charging a runtime failure.
pub fn stage(name: &'static CStr) {
    c::set_stage(CText::of(name));
}

/// Overwrite the previous stage even on a second failure.
pub fn fail(why: &'static CStr) {
    stage(why);
    c::count_failure();
}

/// Reserve an index before copying the completed row, including for a declined play.
pub fn publish(row: &PlayRow) {
    let index = (c::reserve_row() as u64).wrapping_sub(1);
    c::publish_row(index % RING, row);
}
