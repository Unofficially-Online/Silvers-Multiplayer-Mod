//! At the stop: X4's entry back.
use super::c_api;
use super::state::STATE;

/// The entry's bytes back by CAS; installed stays when the entry is not ours (C: animl_restore).
pub fn restore() {
    if STATE.installed.get() != 0 && c_api::entry_restore() {
        STATE.installed.set(0);
    }
}
