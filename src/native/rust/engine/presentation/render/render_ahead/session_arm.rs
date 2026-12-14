//! The UI can change the switch independently of arming. Loading the UI again preserves that choice.
use super::c_api::{self, HORIZON_MAX, PILOT_SLOTS, PRESENT};

/// The effective lead used by the current player's own prediction, or the test's override.
pub fn horizon() -> f64 {
    if c_api::has_override() != 0 {
        return c_api::override_steps();
    }
    if c_api::prediction_armed() == 0
        || c_api::prediction_mode() != PRESENT
        || c_api::slot() < 1
        || c_api::slot() > PILOT_SLOTS
    {
        return 0.0;
    }
    let i = c_api::slot() - 1;
    if c_api::enabled(i) != 0
        && c_api::ready(i) != 0
        && c_api::effective(i).is_finite()
        && c_api::effective(i) > 0.0
        && c_api::effective(i) <= HORIZON_MAX as f64
    {
        return c_api::effective(i);
    }
    0.0
}

/// Clear only the predictions and their live count.
pub fn reset() {
    c_api::clear_table();
    c_api::set_count(0);
}

/// Before tick one, install the HUD pair once both prediction and motion display are armed.
pub fn arm(on: i32) -> bool {
    if on != 0 && on != 1 {
        return false;
    }
    if c_api::armed() != 0 {
        return true;
    }
    if c_api::issued() != 0 || c_api::motion_mode() == 0 || c_api::prediction_armed() == 0 {
        return false;
    }
    reset();
    c_api::set_ramp(0.0);
    c_api::set_on(on);
    c_api::set_armed(1);
    c_api::install_enter();
    c_api::install_leave();
    true
}

/// Leave a replacement callback pair alone if the enter hook is no longer ours.
pub fn restore() {
    c_api::set_armed(0);
    c_api::set_on(0);
    if c_api::owns_enter() != 0 {
        c_api::clear_enter();
        c_api::clear_leave();
    }
}
