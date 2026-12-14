//! The stop: GetPlayerSpeed's hook out (the C kept part) and own_predict's motion path unhooked.
use x4::CText;

use super::c_api;
use super::state::STATE;

/// At the session's stop (othr_restore).
pub fn restore() {
    c_api::hook_uninstall();
    if c_api::motion_path_is_ours() != 0 {
        c_api::motion_path_set(false);
    }
    STATE.arming.armed.set(false);
    STATE.arming.why.set(CText::of(c"stopped"));
}
