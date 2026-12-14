//! Arm without consulting the image until the gate verifies the game.
use x4::{CText, os, thread};

use super::types::{EXTRAPOLATE, INTERPOLATE, OFF};
use super::{c_api as c, camera_sample, items_sample, pins_verify};

/// Match the complete mode name, including its length.
pub fn mode(name: &[u8]) -> i32 {
    match name {
        b"extrapolate" => EXTRAPOLATE,
        b"interpolate" => INTERPOLATE,
        _ => OFF,
    }
}

/// Report unknown modes and the initial state as off.
pub fn name(mode: i32) -> CText {
    match mode {
        EXTRAPOLATE => CText::of(c"extrapolate"),
        INTERPOLATE => CText::of(c"interpolate"),
        _ => CText::of(c"off"),
    }
}

/// Record a pending arm without sampling memory before boot.
pub fn arm(camera: bool, mode: i32, started: bool) -> bool {
    let slot = if camera { &c::camera_mode } else { &c::motion_mode };
    if !matches!(mode, EXTRAPOLATE | INTERPOLATE) {
        return false;
    }
    if started {
        return slot.get() == mode;
    }
    if c::fps() == 0 || c::pins_checked.get() < 0 {
        c::set_stage(CText::of(c"refused"));
        return false;
    }
    slot.set(mode);
    c::armed.set(1);
    c::pending_arm.set(1);
    c::restored.set(1);
    c::set_stage(CText::of(c"pending"));
    c::set_why(CText::of(c"-"));
    c::clear_failures();
    camera_sample::reset();
    items_sample::reset();
    c::exchange_active(0);
    true
}

/// Activate once the verified image is available, then monitor render failures.
pub fn check() -> bool {
    if c::armed.get() == 0 {
        return true;
    }
    if c::pending_arm.get() != 0 {
        c::pending_arm.set(0);
        if c::base().is_null() || !pins_verify::pins() {
            pins_verify::fail(CText::of(c"pins"));
            return false;
        }
        c::set_stage(CText::of(c"armed"));
        c::exchange_active(1);
    }
    c::failure_count() == 0
}

/// A draw in flight on another thread restores its own blocks and bank.
pub fn restore() {
    c::exchange_active(0);
    c::pending_arm.set(0);
    if c::armed.get() == 0 {
        return;
    }
    for _ in 0..200 {
        if c::open() == 0 || os::thread_id() == c::open_thread() {
            break;
        }
        thread::sleep(1);
    }
    let done = c::open() == 0 && c::swap_count.get() == 0 && c::cam_open_count.get() == 0;
    c::restored.set(i32::from(done));
    if c::failed() == 0 {
        c::set_stage(CText::of(c"stopped"));
    }
}
