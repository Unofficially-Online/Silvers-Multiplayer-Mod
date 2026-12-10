//! The apply's NotifyShapeChanged with new mass properties for every body (C: sorder_notify_with up to the
//! original's call).
use super::c_api;
use super::ready;
use super::state::STATE;
use super::types::{BOOT_ADMITTED, UPDATE_MASS_MASK};

/// The update word the original gets: when ready and no mass update was asked, a mass update (counted).
pub fn filter_update(update: u64) -> u64 {
    if ready() && update & UPDATE_MASS_MASK == 0 {
        STATE.counts.mass_forced.bump();
        if c_api::boot_phase() != BOOT_ADMITTED {
            STATE.counts.boot_forced.bump();
        }
        return (update & !UPDATE_MASS_MASK) | 1;
    }
    update
}
