//! The stop: the entry back to X4's update; a foreign value stays (C: nav_player_restore).
use super::c_api;
use super::state::STATE;

/// Give the controller's entry back.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if c_api::entry_to_x4() == 0 {
        return; // a foreign value stays
    }
    STATE.installed.set(false);
    STATE.restored.set(true);
}
