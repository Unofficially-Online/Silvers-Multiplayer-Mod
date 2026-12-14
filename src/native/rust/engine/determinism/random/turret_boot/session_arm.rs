//! The arming (C's tboot_arm): before the snapshot load and the first admitted step, on the UI thread.
use x4::{CText, gate};

use super::c_api;
use super::state::STATE;

/// gate.turret_boot(): true when armed (now or already).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return gate::active();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        STATE.why.set(CText::of(c"late"));
        return false;
    }
    if !c_api::pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    if !c_api::install() {
        return false;
    }
    STATE.armed.set(1);
    true
}
