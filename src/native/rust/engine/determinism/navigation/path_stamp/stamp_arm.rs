//! Arming with gate.path_parallel's fourth argument, on the UI thread before the first admitted frame
//! (C: pstamp_read_limit, pstamp_pins, pstamp_arm).
use x4::Ordering;
use x4::data::navigation_controller;

use super::c_api;
use super::state::{STATE, stage};
use super::types::{MODE_CHECK, MODE_ON};

/// Bytes of the limit's load instruction: the four opcode bytes and the rip displacement.
const LOAD_BYTES: usize = 8;
/// Bytes of the opcode before the displacement.
const OPCODE_BYTES: usize = 4;

/// The refresh's waypoint time limit from its own load (a rip-relative constant: the running build's).
pub fn read_limit() -> bool {
    let load_at = navigation_controller::function::REFRESH_FROM_PATHING_STATE
        .entry()
        .offset(navigation_controller::proposed::REFRESH_LIMIT_LOAD as usize);
    let mut load = [0u8; LOAD_BYTES];
    if !load_at.read_slice(&mut load) {
        return false;
    }
    let mut opcode = [0u8; OPCODE_BYTES];
    opcode.copy_from_slice(&load[..OPCODE_BYTES]);
    if u32::from_le_bytes(opcode) != navigation_controller::proposed::REFRESH_LIMIT_LOAD_OPCODE {
        return false;
    }
    let mut displacement = [0u8; LOAD_BYTES - OPCODE_BYTES];
    displacement.copy_from_slice(&load[OPCODE_BYTES..]);
    let displacement = i32::from_le_bytes(displacement);
    // C's pointer arithmetic: the instruction's end plus the signed displacement.
    let Some(limit) = load_at.offset(LOAD_BYTES).offset(displacement as isize as usize).read::<f64>() else {
        return false;
    };
    if !(-1.0..0.0).contains(&limit) {
        return false;
    }
    STATE.switches.limit.set(limit);
    true
}

/// X4's code the stamps depend on still matches: path_determinism's pins and PostTransitionEvents whole.
fn pins() -> bool {
    c_api::path_det_pins() != 0
        && x4::pin_ok(&navigation_controller::proposed::function::POST_TRANSITION_EVENTS)
}

/// Arm `mode` (on or check); again: true for the same mode.
pub fn arm(mode: i32) -> bool {
    if mode != MODE_ON && mode != MODE_CHECK {
        return false;
    }
    if STATE.switches.mode.load(Ordering::Relaxed) != 0 {
        return STATE.switches.mode.load(Ordering::Relaxed) == mode;
    }
    if c_api::ppar_installed() == 0
        || c_api::path_det_armed() == 0
        || c_api::path_det_mask() & c_api::PATH_DET_REFRESH_MASK == 0
        || c_api::stats_active() == 0
        || c_api::stats_issued() != 0
        || x4::os::thread_id() != c_api::ui_thread()
    {
        stage(c"state");
        return false;
    }
    if !pins() || !read_limit() {
        stage(c"pins");
        return false;
    }
    if c_api::ppar_lists_event().is_none() {
        c_api::set_ppar_lists_event(x4::thread::event_create(false, false));
    }
    if c_api::ppar_lists_event().is_none() {
        stage(c"event");
        return false;
    }
    stage(c"armed");
    STATE.switches.mode.swap(mode, Ordering::SeqCst);
    true
}
