//! Arming and first-tick checks for sampled shot display.
use x4::{CText, os, thread};

use super::types::{LEAD, MOTION, OFF, PROBE};
use super::{c_api, pins_verify};

/// Parse only the full mode names supplied by the Lua binding.
pub fn mode(text: &[u8]) -> i32 {
    match text {
        b"lead" => LEAD,
        b"motion" => MOTION,
        b"probe" => PROBE,
        _ => OFF,
    }
}

/// Keep the first reason while counting every failure.
pub fn fail(reason: CText) -> bool {
    if c_api::no_reason() != 0 {
        c_api::set_why(reason);
    }
    c_api::set_stage(CText::of(c"failed"));
    c_api::count_failure();
    false
}

/// Invalidate both generations without disturbing their contents.
pub fn reset() {
    c_api::set_valid(0);
    c_api::set_count(1, 0);
    c_api::set_count(0, 0);
}

/// Set the local display policy before start or confirm the same value afterwards.
pub fn bend(on: i32, started: bool) -> bool {
    if on != 0 && on != 1 {
        return false;
    }
    if started {
        return c_api::bend_rule() == on;
    }
    c_api::set_bend_rule(on);
    true
}

/// Arm pending without reading the engine image until the gate tick.
pub fn arm(mode: i32, started: bool) -> bool {
    if !matches!(mode, LEAD | MOTION | PROBE) {
        return false;
    }
    if started {
        return c_api::armed() != 0 && c_api::mode() == mode;
    }
    if c_api::motion_mode() == 0 || c_api::pins_checked() < 0 {
        c_api::set_stage(CText::of(c"refused"));
        return false;
    }
    c_api::set_mode(mode);
    c_api::set_armed(1);
    c_api::set_pending(1);
    c_api::set_restored(1);
    c_api::set_stage(CText::of(c"pending"));
    c_api::set_why(CText::of(c"-"));
    c_api::clear_failures();
    reset();
    c_api::clear_notes();
    c_api::exchange_active(0);
    true
}

/// Require the pins and the note callback before allowing the first frame.
pub fn check() -> bool {
    if c_api::armed() == 0 {
        return true;
    }
    if c_api::pending() != 0 {
        c_api::set_pending(0);
        if c_api::base().is_null() || c_api::display_pins() == 0 || !pins_verify::pins() {
            return fail(CText::of(c"pins"));
        }
        if !pins_verify::move_installed() {
            return fail(CText::of(c"bullet_move"));
        }
        c_api::set_stage(CText::of(c"armed"));
        c_api::exchange_active(1);
    }
    c_api::failures_interlocked() == 0
}

/// Stop new swaps and wait for an in-flight draw on another thread to restore its own pointers.
pub fn restore() {
    c_api::exchange_active(0);
    c_api::set_pending(0);
    if c_api::armed() == 0 {
        return;
    }
    for _ in 0..200 {
        if c_api::open() == 0 || os::thread_id() == c_api::open_thread() {
            break;
        }
        thread::sleep(1);
    }
    c_api::set_restored(i32::from(c_api::open() == 0 && c_api::swap_count() == 0));
    if c_api::failed() == 0 {
        c_api::set_stage(CText::of(c"stopped"));
    }
}
