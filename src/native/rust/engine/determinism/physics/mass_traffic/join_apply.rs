//! The main-thread frame boundary and the short wait made on the RegionManager thread.
use x4::{gate, os, thread};

use super::types::{AFTER, BEFORE, RECORD_US, STRIDE_MAX, SYNC};
use super::{c_api, passes_hold, passes_wait, x4_needs};

/// More frame-start waits than returns means MoveWorker has already issued both kicks.
pub fn parked() -> bool {
    c_api::waits() > c_api::wakes()
}

/// Count only successful delayed parks. A teardown or timeout has the distinct result two.
pub fn synced_now() -> i32 {
    if c_api::active() == 0 || c_api::region().fields().mode.get() != SYNC {
        return 0;
    }
    if parked() {
        return 1;
    }
    if c_api::on_region_thread() == 0 {
        return 0;
    }
    let frequency = os::performance_frequency();
    let start = os::performance_counter();
    loop {
        if x4_needs::tearing_down() {
            return 2;
        }
        let now = os::performance_counter();
        let us = passes_wait::microseconds(start, now, frequency).unwrap_or(RECORD_US);
        if parked() {
            c_api::count_record_wait();
            if us > c_api::record_max() {
                c_api::set_record_max(us);
            }
            return 1;
        }
        if us >= RECORD_US {
            return 2;
        }
        thread::switch_to_thread();
    }
}

/// The join save's quiet window includes both endpoints.
pub fn quiet(tick: u64) -> bool {
    c_api::QUIET_TO.get() != 0 && tick >= c_api::QUIET_FROM.get() && tick <= c_api::QUIET_TO.get()
}

/// Cover an upcoming save without moving the start of an already covering window.
pub fn quiet_at(save: u64, now: u64) -> bool {
    if save == 0 || save < now {
        return false;
    }
    let mut from = save.saturating_sub(BEFORE).max(1);
    if from <= now {
        from = now.wrapping_add(1);
    }
    let through = save.wrapping_add(AFTER);
    let old = c_api::QUIET_TO.get();
    if old != 0 && old.wrapping_add(1) >= from && through <= old {
        return true;
    }
    c_api::QUIET_FROM.set(from);
    c_api::QUIET_TO.set(through);
    true
}

/// Only a synchronized pass with a live task needs the MoveWorker to be parked before the join.
fn need_park() -> bool {
    let traffic = c_api::traffic();
    let region = c_api::region();
    (traffic.fields().mode.get() == SYNC && !traffic.task().is_null())
        || (region.fields().mode.get() == SYNC && !region.task().is_null())
}

/// Decide which kicks to suppress at the end of the next frame.
fn next_frame(next: u64, parked: bool, own: bool) {
    let traffic = c_api::traffic();
    let region = c_api::region();
    let stride = u64::from(c_api::STRIDE.get());
    if stride > 1 && parked && !next.is_multiple_of(stride) {
        traffic.hold();
        region.hold();
    }
    if own && region.fields().held.get() == 0 {
        region.hold();
        c_api::OWN_ONLY.set(region.fields().held.get());
    }
    if parked && quiet(next) && traffic.fields().held.get() == 0 {
        traffic.hold();
        c_api::count_quiet();
    }
}

/// Join traffic then region, returning the held bytes before either pass is inspected.
pub fn join(tick: u64, timeout: u32) -> bool {
    if let Some(watch) = c_api::join_watch() {
        watch(tick);
    }
    if c_api::active() == 0 {
        return true;
    }
    let need = need_park();
    let start = os::tick_count64();
    while need && !parked() {
        if os::tick_count64().wrapping_sub(start) >= u64::from(timeout) {
            return c_api::fail(c"worker");
        }
        thread::switch_to_thread();
    }
    let parked = parked();
    let region = c_api::region();
    let own = c_api::OWN.get() != 0 && parked && region.fields().mode.get() == SYNC;
    if own {
        passes_hold::start_region(tick);
    }
    if passes_hold::give_back() {
        c_api::count_skip();
    }
    if !passes_wait::join(c_api::traffic(), tick, timeout, parked)
        || !passes_wait::join(region, tick, region.fields().timeout_ms.get(), parked)
    {
        return false;
    }
    next_frame(tick.wrapping_add(1), parked, own);
    true
}

/// A selected stride can be repeated during a UI reload, but never changed after issue.
pub fn arm_stride(n: u32) -> bool {
    let synced = c_api::traffic().fields().mode.get() == SYNC || c_api::region().fields().mode.get() == SYNC;
    if c_api::STRIDE.get() != 1 || gate::tick() != 0 {
        return n == c_api::STRIDE.get() && synced;
    }
    if !(1..=STRIDE_MAX).contains(&n) || !synced || !gate::active() || !gate::on_frame_thread() {
        return false;
    }
    c_api::STRIDE.set(n);
    true
}

/// Move responsibility for region pass starts to the join before the first tick.
pub fn arm_region() -> bool {
    if c_api::OWN.get() != 0 {
        return true;
    }
    if c_api::region().fields().mode.get() != SYNC
        || gate::tick() != 0
        || !gate::active()
        || !gate::on_frame_thread()
    {
        return false;
    }
    c_api::OWN.set(1);
    true
}
