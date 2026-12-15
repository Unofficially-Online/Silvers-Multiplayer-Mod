//! The frame check: every site still holds our call.
use super::c_api;
use super::state::STATE;

/// Every gate frame: every site still ours; false = lost, the gate stops with LAUD_STOP_REASON (C: laud_check).
pub fn check() -> bool {
    STATE.installed.get() == 0 || (c_api::sites_hold() && c_api::alert_sites_hold() != 0)
}
