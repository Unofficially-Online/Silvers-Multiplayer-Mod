//! The wreck clock (diagnostic; C's wreck_clock_pose, wreck_clock_arm, wreck_clock_restore): the wreck
//! controller's pose entry swapped to a recorder that notes each call in a tick window, then runs X4's.
use x4::c::Opaque;
use x4::data::linear_deceleration_controller::proposed::function::POSE_AT_TIME_DECELERATING_E27580 as X4_POSE;
use x4::data::{
    image as image_facts, linear_deceleration_controller, movement_controller_interface, thread_state,
};
use x4::{Address, gate, os, stack, tls};

use super::types::PoseFn;
use super::{c_api, rows_note, state::STATE};

/// The wreck controller's pose entry (C's WRECK_CLOCK_SLOT).
const POSE_ENTRY: u32 = linear_deceleration_controller::global::VTABLE.rva
    + movement_controller_interface::slot::POSE.offset() as u32;
/// The return addresses the recorder looks at (C's frames[8]).
const WINDOW: usize = 8;

/// X4's pose function of a decelerating wreck controller as an address.
fn x4_pose_address() -> Address {
    X4_POSE.entry()
}

/// The recorder: notes the call (time, the thread's game times, the thread, X4's callers), then X4's pose.
#[inline(always)]
pub fn pose(this: Opaque, out: Opaque, time: f64, flag: u64) -> u64 {
    let mut chain = [0u32; 4];
    stack::capture_rvas_below(1, WINDOW, image_facts::rva::END, &mut chain);
    let block = tls::x4_block();
    let (cur, prev) = if block.is_null() {
        (0, 0)
    } else {
        (
            block.offset(thread_state::GAME_TIME).load_plain::<u64>(),
            block.offset(thread_state::PREVIOUS_TIME).load_plain::<u64>(),
        )
    };
    let thread = os::thread_id();
    let which = if thread == gate::frame_thread() {
        0
    } else if thread == c_api::main_thread() {
        1
    } else {
        2
    };
    rows_note::wreck_note(this, time, cur, prev, which, &chain);
    X4_POSE.as_c_fn::<PoseFn>()(this, out, time, flag)
}

/// gate.wreck_clock(first, last): the recorder in the pose entry for ticks first..last, before the first step
/// on the UI thread; once armed, true only for the same window.
pub fn arm(first: u64, last: u64) -> bool {
    if STATE.wreck_installed.get() != 0 {
        return first == STATE.wreck_first.get() && last == STATE.wreck_last.get();
    }
    if first == 0 || last < first || gate::tick() != 0 || !gate::on_frame_thread() {
        return false;
    }
    STATE.wreck_first.set(first);
    STATE.wreck_last.set(last);
    if !c_api::swap_at(POSE_ENTRY, x4_pose_address(), c_api::pose_hook()) {
        STATE.wreck_last.set(0);
        return false;
    }
    STATE.wreck_installed.set(1);
    true
}

/// At the stop: X4's pose back in the entry.
pub fn restore() {
    if STATE.wreck_installed.get() != 0 && c_api::swap_at(POSE_ENTRY, c_api::pose_hook(), x4_pose_address()) {
        STATE.wreck_installed.set(0);
    }
}
