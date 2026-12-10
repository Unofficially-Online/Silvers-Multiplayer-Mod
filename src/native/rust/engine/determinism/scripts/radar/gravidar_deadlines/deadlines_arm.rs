//! Arming before the load, after native_gate_gravidar_time_sync: U::Sector's Move slot to our hook
//! (C: gdl_arm; idempotent on a loading-UI reload).
use x4::Ordering;

use super::c_api;
use super::state::{STATE, stage};

/// Arm the hook; again: whether the session is active and the slot ours.
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return c_api::stats_active() != 0 && STATE.installed.is_set();
    }
    if c_api::stats_active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || x4::os::thread_id() != c_api::ui_thread()
        || c_api::world_identity_installed() == 0
        || c_api::gravidar_time_sync() == 0
    {
        return false;
    }
    if c_api::pinned() == 0 {
        stage(c"pins");
        return false;
    }
    STATE.seen.fill(0);
    STATE.seen_count.set(0);
    STATE.admitted.set(false);
    if c_api::slot_to_hook() == 0 {
        stage(c"slot");
        return false;
    }
    STATE.installed.set(true);
    STATE.armed.set(true);
    stage(c"armed");
    STATE.active.swap(1, Ordering::SeqCst);
    true
}
