//! The calls aimed at the thunk.
use super::c_api;
use super::sites_restore::sites_restore;
use super::state::STATE;
use super::types::SITES;

/// Prepare all three blocks (any refusal: nothing swapped), then swap each, putting the installed ones back on the
/// first failure; whether all three are ours (C's md_timed_arm's two loops).
pub fn sites_install() -> bool {
    if !(0..SITES).all(c_api::prepare) {
        return false;
    }
    for i in 0..SITES {
        if !c_api::swap_in(i) {
            sites_restore();
            return false;
        }
        STATE.installed.set_at(i, 1);
    }
    true
}
