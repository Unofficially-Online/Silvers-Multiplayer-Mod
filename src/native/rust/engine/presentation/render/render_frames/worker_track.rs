//! The MoveWorker side of a render-only frame and slot 10's times (C's rf_path_release, rf_worker_end,
//! rf_slot10_done).
use core::ffi::c_long;

use x4::c::Opaque;
use x4::data::pathing_manager;
use x4::{CText, image, os};

use super::c_api;
use super::clock_read::{qpc, us};
use super::failure_note::fail;
use super::state::STATE;
use super::types::STOP_REASON;

/// The pathing kick of a render-only frame (the path_release hook, X4's frame thread): no pass, no join, none of
/// the per-step work. True when it was that kick.
pub fn path_release(semaphore: Opaque, count: c_long, previous_asked: bool) -> bool {
    // Anything else stops the session (false: the caller then releases the semaphore as asked).
    let manager = image::load_global(&pathing_manager::global::INSTANCE);
    if os::thread_id() != c_api::ui_thread()
        || manager.is_null()
        || count != 1
        || previous_asked
        || semaphore.value() != manager.offset(pathing_manager::START_SEMAPHORE).load_plain::<usize>()
    {
        fail(CText::of(c"pathing_kick"));
        c_api::finish(STOP_REASON);
        return false;
    }
    STATE.mw_started.set(qpc());
    STATE.mw_frames.bump();
    true
}

/// The MoveWorker back in its frame-start wait (mt_wait): the render-only frame's own time.
pub fn worker_end() {
    if STATE.mw_started.get() == 0 {
        return;
    }
    STATE.mw_us.set(us(qpc().wrapping_sub(STATE.mw_started.get())));
    STATE.mw_started.set(0);
}

/// Slot 10's duration (the render RNG wrapper): in a render-only frame, or in the step's frame.
pub fn slot10_done(ticks: i64) {
    let us = us(ticks);
    if c_api::frame_open_read() != 0 {
        STATE.slot10_r_us.set(us);
        STATE.slot10_r_calls.bump();
    } else {
        STATE.slot10_step_us.set(us);
    }
}
