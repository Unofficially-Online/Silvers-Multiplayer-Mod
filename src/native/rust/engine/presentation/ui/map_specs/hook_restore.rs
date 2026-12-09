//! The tick check (the entry still jumps to us) and the stop (X4's bytes back by the CAS).
use super::c_api;
use super::state::STATE;
use super::types::MODE_OFF;

/// Every gate tick: the entry still jumps to us; false = lost, the gate stops (C: mspec_intact).
pub fn intact() -> bool {
    STATE.installed.get() == 0 || c_api::entry_holds_jump()
}

/// The stop: X4's entry back, the mode off (C: mspec_restore).
pub fn restore() {
    if STATE.installed.get() != 0 && c_api::entry_restore() {
        STATE.installed.set(0);
    }
    STATE.mode.set(MODE_OFF);
}
