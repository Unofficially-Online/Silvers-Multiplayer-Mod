//! The four hooks retain the original Win32 return values and the caller's output pointers.
use x4::data::{mass_traffic, move_worker};
use x4::{Address, Row, gate, image, os, thread};

use super::types::{OFF, QUIT_MS, SYNC};
use super::{c_api, passes_hold};

/// Reset the per-frame counters only on the first counted try of a new frame.
fn roll() {
    if c_api::FRAME.get() != gate::tick() {
        c_api::FRAME.set(gate::tick());
        c_api::reset_tries();
        c_api::reset_skips();
    }
}

/// Count a failed try after a synchronized pass has joined as a gate failure.
fn skipped() {
    c_api::count_try_failed();
    c_api::count_frame_failed();
    if c_api::FIRST_SKIP.get() == 0 {
        c_api::FIRST_SKIP.set(if gate::tick() != 0 { gate::tick() } else { 1 });
    }
    let traffic = c_api::traffic();
    if traffic.fields().mode.get() == SYNC && traffic.fields().joins.get() != 0 {
        c_api::fail(c"skipped");
    }
}

/// Try the lock first, recording only active attempts on the mass traffic lock.
pub fn try_enter(lock: Address) -> i32 {
    let result = c_api::try_lock(lock);
    if lock == image::address(mass_traffic::global::LOCK.rva)
        && c_api::active() != 0
        && c_api::traffic().fields().mode.get() != OFF
        && (gate::boot_mode() == 0 || gate::boot_phase() == 3)
    {
        roll();
        c_api::count_try();
        c_api::count_frame_try();
        if result == 0 {
            skipped();
        }
    }
    result
}

/// Mark the simulation and render frame ends before publishing the worker's park.
pub fn wait(handle: Address, ms: u32) -> u32 {
    let counted = !handle.is_null() && handle == image::load_global(&move_worker::global::SEM_SIM_START);
    if counted {
        c_api::sim_end();
        c_api::worker_end();
        c_api::count_wait();
    }
    let result = c_api::wait(handle, ms);
    if counted {
        c_api::count_wake();
    }
    result
}

/// Latch the camera poses before the frame-end release can wake any pass.
pub fn pose_release(handle: Address, count: i32, previous: Address) -> i32 {
    if !handle.is_null()
        && handle == image::load_global(&move_worker::global::SEM_SIM_DONE)
        && c_api::active() != 0
    {
        c_api::latch(c_api::traffic().running() || c_api::region().running());
    }
    c_api::release(handle, count, previous)
}

/// Wait in slices, including the final zero-duration wait when a finite budget expires.
fn slices(handle: Address, ms: u32, start: u64) -> u32 {
    loop {
        passes_hold::teardown_watch();
        let elapsed = os::tick_count64().wrapping_sub(start);
        let slice = if ms == thread::WAIT_FOREVER {
            QUIT_MS
        } else {
            u64::from(ms).saturating_sub(elapsed).min(u64::from(QUIT_MS)) as u32
        };
        let result = c_api::wait(handle, slice);
        if result != thread::WAIT_TIMED_OUT || slice == 0 {
            return result;
        }
    }
}

/// Write the complete shutdown diagnostic, including its Windows line ending.
fn note(gave: u64, start: u64, result: u32) {
    let mut line = [0; 256];
    let tick = gate::tick();
    let gives = c_api::GIVES.get().wrapping_sub(gave);
    let elapsed = os::tick_count64().wrapping_sub(start);
    let mut row = Row::begin(&mut line);
    row.format_u64(c"[X4LAN] NATIVE_GATE EXIT_NOTE what=pass_given tick=%llu", tick);
    row.format_u64(c" gives=%llu", gives);
    row.format_u64(c" waited_ms=%llu", elapsed);
    row.format_u32(c" stride=%u", c_api::STRIDE.get());
    row.format_u32(c" result=%u\r\n", result);
    let n = row.end();
    if n > 0 {
        c_api::crash_note(&line[..n as usize]);
    }
}

/// On the main thread only, tell the session about shutdown and return held passes between waits.
pub fn quit_wait(handle: Address, ms: u32) -> u32 {
    if os::thread_id() != c_api::main_thread() {
        return c_api::wait(handle, ms);
    }
    c_api::leave(6);
    c_api::count_quit_wait();
    let gave = c_api::GIVES.get();
    let start = os::tick_count64();
    let result = slices(handle, ms, start);
    if c_api::GIVES.get() != gave {
        c_api::add_quit_gives(c_api::GIVES.get().wrapping_sub(gave));
        note(gave, start, result);
    }
    result
}
