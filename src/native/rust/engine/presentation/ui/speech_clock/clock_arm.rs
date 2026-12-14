//! Arming at the session's start (UI thread, before the first tick); the clock is set by the first gated frame.
use x4::{CText, gate};

use super::pins_verify::pins;
use super::state::STATE;

/// Arm once: 1 armed (or already armed while a session runs), 0 refused (C: sclock_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return gate::active();
    }
    if !gate::active() || gate::tick() != 0 || !gate::on_frame_thread() {
        return false;
    }
    if !pins() {
        STATE.stage.set(CText::of(c"pins"));
        return false;
    }
    STATE.armed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
