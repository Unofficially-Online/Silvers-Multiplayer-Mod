//! The arm before the load.
use x4::os;

use super::c_api;
use super::pins_verify::pins_verify;
use super::sites_count::sites_count;
use super::sites_install::sites_install;
use super::state::STATE;
use super::types::{MASK_MD, SITES};

/// Arm at boot before the load, after the script RNG (C's md_timed_arm); a reload: whether it still holds.
/// Refused without the script RNG's MD bit, the thunk slot or any pin; a partial install is rolled back.
pub fn arm() -> bool {
    if STATE.armed.get() != 0 {
        return c_api::stats_active() && sites_count() == SITES as u32;
    }
    if !c_api::stats_active()
        || !c_api::boot_mode()
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    if !c_api::script_rng_armed()
        || c_api::script_rng_mask() & MASK_MD == 0
        || !c_api::thunk_present()
        || !pins_verify()
        || !c_api::thunk_slot_ready()
    {
        return false;
    }
    if !sites_install() {
        return false;
    }
    STATE.armed.set(1);
    true
}
