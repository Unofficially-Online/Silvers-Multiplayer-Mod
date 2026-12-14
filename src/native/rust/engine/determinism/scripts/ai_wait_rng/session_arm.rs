//! Arming before the load, the per-tick ownership check and the restore at the stop. The entry patch itself is
//! world wait's (shared) or the kept C part ai_wait_install.
use x4::data::wait_action;
use x4::{Ordering, gate};

use super::c_api;
use super::state::STATE;

/// World wait's entry is installed and still holds our jump (C's ai_wait_entry_owned).
pub fn entry_verify() -> bool {
    c_api::world_wait_installed()
        && wait_action::function::REATTACH
            .entry()
            .read::<u64>()
            .is_some_and(|entry| entry == c_api::world_wait_patched())
}

/// The shared entry is still ours, or there is nothing to own (C's ai_wait_owned; every gate tick).
pub fn owned_verify() -> bool {
    STATE.armed.get() == 0 || !c_api::world_wait_installed() || entry_verify()
}

/// Once at boot, before the load (a reload arms again): an entry already installed must be ours (shared), else
/// world wait's pins are checked and our entry patch installed (C's ai_wait_arm).
pub fn arm() -> bool {
    if STATE.armed.get() != 0 {
        return gate::active() && STATE.active.load(Ordering::SeqCst) != 0 && entry_verify();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !c_api::thunk_present()
        || !c_api::world_identity_installed()
        || c_api::world_wait_restoring()
        || !c_api::world_wait_thunk_matches()
    {
        return false;
    }
    if c_api::world_wait_installed() {
        if !entry_verify() {
            return false;
        }
        STATE.shared.set(1);
    } else if !c_api::world_wait_pins() || !c_api::install() {
        return false;
    }
    STATE.armed.set(1);
    STATE.active.swap(1, Ordering::SeqCst);
    true
}

/// At the stop, after world wait's restore: no more keys; restored when the entry is X4's again (C's
/// ai_wait_restore). Open calls restore their own words.
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.active.swap(0, Ordering::SeqCst);
    STATE.restored.set(i32::from(!c_api::world_wait_installed()));
}
