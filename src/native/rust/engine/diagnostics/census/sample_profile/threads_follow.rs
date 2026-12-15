//! UI setup and shutdown, and the worker's handoff to a new target between samples.
use core::sync::atomic::Ordering::Relaxed;

use x4::{Address, CText, os, thread};

use super::counts_record::add;
use super::state::STATE;
use super::{c_api, modules_find, sampler_run};

/// The worker needs these three rights on both the initial thread and every replacement.
const ACCESS: u32 = thread::OPEN_SUSPEND_RESUME | thread::OPEN_GET_CONTEXT | thread::OPEN_QUERY;

/// Retain the old target on any failure to acquire the new thread or its stack bounds.
pub fn follow(id: u32) -> bool {
    if id == STATE.target_id.get() && STATE.target.get().is_some() {
        return true;
    }
    let Some(handle) = thread::open(id, ACCESS) else {
        return false;
    };
    let Some(teb) = c_api::thread_environment(STATE.query.get(), handle) else {
        handle.close();
        return false;
    };
    if let Some(old) = STATE.target.get() {
        old.close();
    }
    STATE.target.set(Some(handle));
    STATE.teb.set(teb);
    STATE.target_id.set(id);
    add(&STATE.totals.retargets, 1);
    true
}

/// Clear the session's totals and rankings, preserving the function labels and reference offsets.
fn reset_counts() {
    for mark in &STATE.marks {
        mark.step.set(0);
        mark.count.set(0);
    }
    for table in [&STATE.inner, &STATE.gate, &STATE.callers] {
        for bucket in &table.counts {
            bucket.clear();
        }
        table.len.set(0);
    }
    STATE.leaf_count.set(0);
    let counts = &STATE.totals;
    counts.samples.store(0, Relaxed);
    counts.step.store(0, Relaxed);
    counts.walked.store(0, Relaxed);
    counts.leaf_x4.store(0, Relaxed);
    counts.leaf_gate.store(0, Relaxed);
    counts.leaf_other.store(0, Relaxed);
    counts.leaf_unknown.store(0, Relaxed);
    counts.truncated.store(0, Relaxed);
    counts.unwalked.store(0, Relaxed);
    counts.faults.store(0, Relaxed);
    counts.failed.store(0, Relaxed);
    counts.dropped.store(0, Relaxed);
    counts.frames.store(0, Relaxed);
    counts.pause_us.store(0, Relaxed);
    counts.pause_max_us.store(0, Relaxed);
}

/// Only a matching repeat succeeds after the one-time setup.
pub fn arm(period: u32, image: usize) -> bool {
    if STATE.armed.get() != 0 {
        return STATE.period_ms.get() == period;
    }
    if !(1..=50).contains(&period) || c_api::active() == 0 || os::thread_id() != c_api::ui_thread_id() {
        return false;
    }
    if !modules_find::tables(image) {
        STATE.stage.set(CText::of(c"tables"));
        return false;
    }
    reset_counts();
    STATE.teb.set(c_api::current_teb());
    STATE.target_id.set(os::thread_id());
    STATE.totals.retargets.store(0, Relaxed);
    STATE.query.set(c_api::thread_query());
    let Some(target) = c_api::duplicate(ACCESS) else {
        STATE.stage.set(CText::of(c"handle"));
        return false;
    };
    STATE.target.set(Some(target));
    let stop = thread::event_create(true, false);
    STATE.stop_event.set(stop);
    STATE.period_ms.set(period);
    let worker = stop.and_then(|_| thread::start(0, sampler_run::run, Address::NULL, 0));
    STATE.thread.set(worker);
    let Some(worker) = worker else {
        if let Some(event) = stop {
            event.close();
        }
        target.close();
        STATE.target.set(None);
        STATE.stop_event.set(None);
        STATE.stage.set(CText::of(c"thread"));
        return false;
    };
    worker.set_priority(c_api::PRIORITY_HIGHEST);
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"sampling"));
    true
}

/// Wait for the current walk to finish. On a timeout the worker still owns all its handles.
pub fn restore() {
    let Some(worker) = STATE.thread.get() else {
        return;
    };
    let stop = STATE.stop_event.get().expect("active sampler has a stop event");
    stop.set();
    if worker.wait(5000) != thread::WAIT_SIGNALLED {
        STATE.stage.set(CText::of(c"stop_timeout"));
        return;
    }
    worker.close();
    stop.close();
    if let Some(target) = STATE.target.get() {
        target.close();
    }
    STATE.target.set(None);
    STATE.stop_event.set(None);
    STATE.thread.set(None);
    STATE.target_id.set(0);
    STATE.stage.set(CText::of(c"stopped"));
}

/// Select the thread whose pass will supply the step and spike windows.
pub fn select(name: &[u8]) -> bool {
    if STATE.armed.get() == 0 {
        return false;
    }
    let pass = match name.split(|&b| b == 0).next() {
        Some(b"region") => 1,
        Some(b"traffic") => 2,
        _ => return false,
    };
    STATE.other.store(pass, Relaxed);
    true
}

/// The default target follows the UI thread on every sample, including a change after loading.
pub fn target() -> Option<(u32, i32)> {
    let pass = STATE.other.load(Relaxed);
    if pass == 0 {
        return Some((c_api::ui_thread_id(), -1));
    }
    let task = c_api::pass_task(pass);
    let busy = !task.is_null() && c_api::pass_ready(pass, task) == 0;
    let id = c_api::pass_id(pass);
    (id != 0).then_some((id, i32::from(busy)))
}
