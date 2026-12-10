//! The kill site back to X4's own call (pfbody_kill_uninstall); the stub stays on the near page and answers as X4
//! would for a call still in flight.
use super::c_api;
use super::state::STATE;

/// X4's bytes back at the kill site in one compare-and-swap: whether the guard is out (pfbody_kill_uninstall).
pub fn uninstall() -> bool {
    if !STATE.kill_installed.is_set() {
        return true;
    }
    if c_api::kill_site_swap_out() == 0 {
        return false;
    }
    STATE.kill_installed.set(false);
    true
}
