//! At the stop: the wrappers leave the player timer, before the timer's own restore (C: hzc_restore).
use super::c_api;
use super::state::STATE;

/// Take the wrappers out of the player timer; X4's own schedule resumes within a second.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    c_api::pt_hazard_remove();
    STATE.installed.set(false);
    STATE.restored.set(true);
}
