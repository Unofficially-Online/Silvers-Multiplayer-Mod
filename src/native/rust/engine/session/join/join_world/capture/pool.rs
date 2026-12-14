//! World capture runs the independent C task chains beside the main object walk. Workers keep
//! their own identity caches between batches. The main thread drains the same queue before waiting.

use core::ffi::CStr;

use x4::{Address, CText, os};

use super::super::status_write::JCW_MAX;
use super::super::{events_capture, nav_capture, omega_switched, path_capture, views_weapons, zone_tables};
use super::{Tables, c_api as c, views_grav, walk};

/// The maximum number of persistent workers.
pub const MAX_WORKERS: u32 = 8;
/// A task can chain two sections that must run on the same thread.
pub const CHAIN: u32 = 2;

/// Convert the signed counter difference before casting the result to unsigned microseconds.
fn elapsed(start: i64, end: i64, frequency: i64) -> u64 {
    end.wrapping_sub(start).wrapping_mul(1_000_000).wrapping_div(frequency) as u64
}

/// Reset the main thread's timing list at the start of the capture.
pub fn begin() {
    c::timing_count.set(0);
    c::set_last_c(os::performance_counter());
}

/// Record a named interval, advancing the clock even when the list is full.
pub fn mark_name(name: CText) {
    let end = os::performance_counter();
    let frequency = os::performance_frequency();
    if c::jcw_count_c() < JCW_MAX as u32 && frequency != 0 {
        c::add_timing_c(name, elapsed(c::last_c(), end, frequency));
    }
    c::set_last_c(end);
}

/// A literal name that remains valid for the next JOIN status row.
pub(super) fn mark(name: &'static CStr) {
    mark_name(CText::of(name));
}

/// Take whole chains by interlocked index. The terminating increment belongs to each caller too.
pub fn drain() {
    let frequency = os::performance_frequency();
    loop {
        let index = c::next_task_c().wrapping_sub(1);
        if index < 0 || index as usize >= c::task_count_c() {
            return;
        }
        let k = index as usize;
        let start = os::performance_counter();
        for i in 0..CHAIN {
            if c::task_present_c(k, i) == 0 {
                break;
            }
            c::run_task_c(k, i);
        }
        let end = os::performance_counter();
        let us = if frequency == 0 { 0 } else { elapsed(start, end, frequency) };
        c::set_task_time_c(k, us);
    }
}

/// Each worker wakes once per batch. Only the last one signals the main thread.
pub fn worker(go: Address) {
    while c::wait_go_c(go) != 0 {
        drain();
        if c::worker_back_c() == 0 {
            c::signal_done_c();
        }
    }
}

/// Allocate the shared completion event once, even for a single-processor host.
fn ensure_done() -> bool {
    if c::pool_done_c().is_null() {
        c::set_pool_done_c(c::pool_event_c());
    }
    !c::pool_done_c().is_null()
}

/// Keep the wake event only when its worker started. The thread handle is never retained.
fn create_worker() -> bool {
    let go = c::pool_event_c();
    if go.is_null() {
        return false;
    }
    let thread = c::pool_spawn_c(go);
    if thread.is_null() {
        c::pool_close_c(go);
        return false;
    }
    c::pool_close_c(thread);
    c::pool_publish_c(go);
    true
}

/// Create at most half the processor count in workers. Keep a partial pool after a failed start.
pub fn make() {
    if c::pool_count.get() != 0 || c::pool_want.get() == 0 {
        return;
    }
    let n = (os::processors() / 2).min(c::pool_want.get()).min(MAX_WORKERS);
    if !ensure_done() {
        return;
    }
    for _ in 0..n {
        if !create_worker() {
            break;
        }
    }
}

/// Publish the table and reset the queue before any worker can wake.
pub fn start(t: Tables) {
    t.publish_batch();
    c::clear_task_times_c();
    c::reset_next_c();
    make();
    c::set_out_c(c::pool_count.get());
    if c::pool_count.get() != 0 {
        c::reset_done_c();
    }
    for i in 0..c::pool_count.get() {
        c::wake_worker_c(i);
    }
}

/// Wait for all writes, then append each task's timing in table order, independent of who ran it.
pub fn finish() {
    drain();
    if c::pool_count.get() != 0 {
        c::wait_done_c();
    }
    mark(c"workers");
    for k in 0..c::task_count_c() {
        if c::jcw_count_c() >= JCW_MAX as u32 {
            break;
        }
        c::add_task_time_c(k);
    }
}

/// Sections that require main-thread locks and scratch space, in capture order.
fn main_sections(t: Tables) {
    views_grav::capture_grav(t);
    mark(c"grav");
    events_capture::capture_jobe(t);
    mark(c"jobe");
    zone_tables::capture_zref(t);
    mark(c"zref");
    views_weapons::capture_viewk(t);
    mark(c"viewk");
}

/// The post-worker sorts, diagnostic watch and final captures. Even a skipped PATH gets its time mark.
fn complete(t: Tables) -> bool {
    t.sort_pcsv();
    if !walk::distinct(t.pilot_solvers(), |r| r.portable, c"pcsv_duplicate") {
        return false;
    }
    omega_switched::sort_omgs(t);
    t.watch_session();
    t.sort_splm();
    t.sort_splme();
    t.sort_splmseg();
    t.sort_bullet();
    let mut previous = None;
    let mut index = 0u32;
    for bullet in t.bullets_mut() {
        index = if previous == Some(bullet.zone) { index.wrapping_add(1) } else { 0 };
        bullet.index = index;
        previous = Some(bullet.zone);
    }
    let keys = nav_capture::capture_keys(t);
    mark(c"keys");
    let ok = keys && path_capture::capture_path(t);
    mark(c"path");
    ok
}

/// Capture at the stop of step T. Even after a failed walk the workers must finish writing into the table.
pub fn world(t: Tables, now: f64) -> bool {
    begin();
    c::capture_now.set(now);
    c::reset_bullets_c();
    start(t);
    let walked = walk::objects(t, now);
    if walked {
        main_sections(t);
    }
    finish();
    walked && complete(t)
}
