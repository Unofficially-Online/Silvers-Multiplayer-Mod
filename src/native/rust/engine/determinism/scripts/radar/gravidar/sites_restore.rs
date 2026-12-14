//! The restore at the stop: the players' and the shadow's sites first, then X4's publish call and slot 7 put back
//! (C's gravidar_restore).
use super::c_api;
use super::sites_install::{swap, unit_swap, x4_apply_entry};
use super::state::STATE;

/// Put back what the install changed; `restored` says whether both are X4's again (set only when something was
/// ours).
pub fn restore() {
    c_api::players_restore();
    // Its sites first: its copies are made in the unit hook.
    c_api::shadow_restore();
    let owned = STATE.installed.get() != 0 || STATE.unit_installed.get() != 0;
    if STATE.installed.get() != 0 && swap(STATE.patched_word.get(), STATE.original_word.get()) {
        STATE.installed.set(0);
    }
    if STATE.unit_installed.get() != 0 && unit_swap(c_api::hook_code(), x4_apply_entry()) {
        STATE.unit_installed.set(0);
    }
    if owned {
        STATE.restored.set(i32::from(STATE.installed.get() == 0 && STATE.unit_installed.get() == 0));
    }
}
