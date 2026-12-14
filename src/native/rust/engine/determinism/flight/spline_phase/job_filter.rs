//! The calculator's two entries while hooked, on X4's calculator thread: the test delay, the phase's hold (a job
//! runs only while the main thread drains, bounded), then X4's own job through its trampoline, timed, counted and
//! rowed when a passenger's window is open (C: scw_delay_wait, scw_phase_hold, scw_hook, scw_steer_hook).
use x4::os::{performance_counter, thread_id};
use x4::thread::sleep;
use x4::{Address, Ordering};

use super::c_api;
use super::job_count::count_job;
use super::key_compute::{route_key, steer_key, steer_shape};
use super::state::STATE;
use super::types::{HOOK_ROW, JOB_ROW, PARKED_ROUTE, PARKED_STEER, WAIT_OBJECT_0};

/// native_gate_spline_calc_delay (test only): the worker sleeps at every job's entry, before the hold, as a worker
/// a busy PC keeps from its processor does.
pub fn wait_delay() {
    let ms = STATE.delay_ms.load(Ordering::SeqCst);
    if ms > 0 {
        STATE.delayed.fetch_add(1, Ordering::SeqCst);
        sleep(ms as u32);
    }
}

/// The phase is on and its event exists but is not set (the main thread is not draining).
fn phase_closed() -> bool {
    c_api::phase_on() != 0 && STATE.phase.event.get().is_some_and(|event| event.wait(0) != WAIT_OBJECT_0)
}

/// Wait for the phase to open, at most the hold bound (counted when it ran anyway); `kind` is what waits
/// (PARKED_ROUTE or PARKED_STEER).
pub fn hold_job(kind: i32) {
    let Some(event) = STATE.phase.event.get() else {
        return;
    };
    if c_api::phase_on() == 0 || event.wait(0) == WAIT_OBJECT_0 {
        return;
    }
    STATE.phase.held.fetch_add(1, Ordering::SeqCst);
    STATE.watch.parked.store(kind, Ordering::SeqCst);
    if event.wait(STATE.phase.hold_ms.get()) != WAIT_OBJECT_0 {
        STATE.phase.timeouts.fetch_add(1, Ordering::SeqCst); // no frame for that long: it runs, counted
    }
    STATE.watch.parked.store(0, Ordering::SeqCst);
}

/// The job's microseconds between two counter readings (0 before the install took the frequency).
fn job_us(start: i64, end: i64) -> i64 {
    let hz = STATE.qpc_hz.get();
    if hz != 0 { (end - start) * 1_000_000 / hz } else { 0 }
}

/// `tick` lies in the window `from..=to` that is on (`to` not 0).
fn in_window(tick: u64, from: u64, to: u64) -> bool {
    to != 0 && tick >= from && tick <= to
}

/// A passenger's row appended, or counted as dropped when it did not fit (`n` 0).
fn append_or_drop(row: &[u8], n: i32) {
    if n != 0 {
        c_api::append(row, n);
    } else {
        STATE.watch.dropped.fetch_add(1, Ordering::SeqCst);
    }
}

/// The gated frame is open now (an interlocked read).
fn frame_open() -> bool {
    STATE.frame_open.load(Ordering::SeqCst) != 0
}

/// The route request's entry: delay, hold, X4's job (`run`), its time and rows; X4's answer.
pub fn run_route(request: Address, run: impl FnOnce() -> u64) -> u64 {
    wait_delay();
    hold_job(PARKED_ROUTE);
    let w = &STATE.watch;
    w.calls.fetch_add(1, Ordering::SeqCst);
    let tick_in = c_api::stats_issued();
    let open_in = frame_open();
    let us_in = c_api::us_since_frame();
    if open_in {
        w.in_frame_calls.fetch_add(1, Ordering::SeqCst);
    }
    let (mut index, mut runtime) = (0u32, 0u64);
    if !request.is_null() {
        // plain reads, as X4's job reads them next
        index = request.offset(x4::data::spline_request::proposed::INDEX).load_plain::<u32>();
        runtime = request.offset(x4::data::spline_request::proposed::RUNTIME_ID).load_plain::<u64>();
    }
    let calc_window = in_window(tick_in, w.from.get(), w.to.get());
    if STATE.watch.xform_on.is_set() && calc_window {
        w.cur_key.set(if runtime != 0 { c_api::portable(runtime) } else { 0 });
        w.cur_index.set(index);
    }
    let key = if w.rqw_to.get() != 0 { route_key(request) } else { 0 };
    let start = performance_counter();
    let result = run();
    let end = performance_counter();
    let us = job_us(start, end);
    count_job(0, key, us);
    if in_window(tick_in, w.rqw_from.get(), w.rqw_to.get()) {
        let mut row = [0u8; JOB_ROW];
        let point = w.point.load(Ordering::SeqCst);
        let n = c_api::job_row(&mut row, tick_in, point, false, key, us, 0.0, 0.0);
        append_or_drop(&row, n);
    }
    let tick_out = c_api::stats_issued();
    let open_out = frame_open();
    let us_out = c_api::us_since_frame();
    if in_window(tick_in, w.from.get(), w.to.get()) {
        let mut row = [0u8; HOOK_ROW];
        let key = if runtime != 0 { c_api::portable(runtime) } else { 0 };
        let ins = (tick_in, open_in, us_in);
        let outs = (tick_out, open_out, us_out);
        let n = c_api::calc_row(&mut row, ins, outs, thread_id(), index, key);
        append_or_drop(&row, n);
    }
    result
}

/// The steering path job's entry (one worker; the job's own code runs unchanged): delay, hold, X4's job (`run`),
/// its time and row.
pub fn run_steer(job: Address, run: impl FnOnce()) {
    wait_delay();
    if phase_closed() {
        STATE.phase.steer_held.fetch_add(1, Ordering::SeqCst);
    }
    hold_job(PARKED_STEER);
    STATE.phase.steer_calls.fetch_add(1, Ordering::SeqCst);
    let w = &STATE.watch;
    let key = if w.rqw_to.get() != 0 { steer_key(job) } else { 0 }; // its inputs, before the job writes
    let tick = c_api::stats_issued();
    let watch = in_window(tick, w.rqw_from.get(), w.rqw_to.get());
    let (mut distance, mut radius) = (0.0, 0.0);
    if watch {
        (distance, radius) = steer_shape(job).unwrap_or((-1.0, -1.0));
    }
    let start = performance_counter();
    run();
    let end = performance_counter();
    let us = job_us(start, end);
    count_job(1, key, us);
    if watch {
        let mut row = [0u8; JOB_ROW];
        let point = w.point.load(Ordering::SeqCst);
        let n = c_api::job_row(&mut row, tick, point, true, key, us, distance, radius);
        append_or_drop(&row, n);
    }
}
