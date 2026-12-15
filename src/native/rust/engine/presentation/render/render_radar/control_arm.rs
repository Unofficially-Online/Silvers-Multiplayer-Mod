//! The UI requests a mode before the session. The first gate tick checks it against the image.
use x4::{CText, os, thread};

use super::types::{OBSERVE, OFF, ROTATE, ROTATE_SIM};
use super::{bars, c_api, pins_verify};

/// Exact, length-delimited strings accepted by the Lua binding.
pub fn mode(text: &[u8]) -> i32 {
    match text {
        b"rotate" => ROTATE,
        b"observe" => OBSERVE,
        b"rotate_sim" => ROTATE_SIM,
        _ => OFF,
    }
}

/// Keep the original reason and count every failure, including nested draws.
pub fn fail(reason: CText) -> bool {
    if c_api::no_reason() != 0 {
        c_api::set_why(reason);
    }
    c_api::set_stage(CText::of(c"failed"));
    c_api::count_failure();
    false
}

/// Repeated requests after the start may only confirm the same rotation and lag policy.
pub fn arm(request: i32, started: bool) -> bool {
    let (mode, lag) = match request {
        ROTATE | OBSERVE => (request, 1),
        ROTATE_SIM => (ROTATE, 0),
        _ => return false,
    };
    if started {
        return c_api::armed() != 0 && c_api::mode() == mode && c_api::lag_on() == lag;
    }
    if c_api::pins_checked() < 0 {
        c_api::set_stage(CText::of(c"refused"));
        return false;
    }
    c_api::set_mode(mode);
    c_api::set_lag_on(lag);
    c_api::set_armed(1);
    c_api::set_pending(1);
    c_api::set_restored(1);
    c_api::set_stage(CText::of(c"pending"));
    c_api::set_why(CText::of(c"-"));
    c_api::clear_failures();
    c_api::exchange_active(0);
    true
}

/// Gate check before drawing, including the shared display pins before the radar pins.
pub fn check() -> bool {
    if c_api::armed() == 0 {
        return true;
    }
    if c_api::pending() != 0 {
        c_api::set_pending(0);
        if c_api::base().is_null() || c_api::display_pins() == 0 || !pins_verify::pins() {
            return fail(CText::of(c"pins"));
        }
        c_api::set_stage(CText::of(c"armed"));
        c_api::exchange_active(1);
    }
    // A changed site disables only the optional bars.
    bars::check();
    c_api::failures_interlocked() == 0
}

/// Stop new draws and give a different rendering thread up to 200 sleeps to finish restoring its banks.
pub fn restore() {
    c_api::exchange_active(0);
    c_api::set_pending(0);
    bars::restore();
    if c_api::armed() == 0 {
        return;
    }
    for _ in 0..200 {
        if c_api::open() == 0 || os::thread_id() == c_api::open_thread() {
            break;
        }
        thread::sleep(1);
    }
    c_api::set_restored(i32::from(c_api::open() == 0 && c_api::camera_count() == 0));
    if c_api::failed() == 0 {
        c_api::set_stage(CText::of(c"stopped"));
    }
}
