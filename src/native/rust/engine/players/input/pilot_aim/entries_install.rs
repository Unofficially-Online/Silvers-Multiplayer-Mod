//! X4's code checked once a session (the pins, with pilot_fire's and stock piloting's transform) and the vtable
//! entries we take, in and out (the table and the swap stay C: c_kept.h, pilot_native's pnat_swap8).
use super::c_api;
use super::state::STATE;
use super::types::ENTRIES;

/// Every pin once per session, with pilot_fire's pins and stock piloting's transform: true when all hold
/// (paim_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        STATE.pins_checked.set(1);
        for i in 0..c_api::pin_count() {
            if !c_api::pin_holds(i) {
                STATE.pins_checked.set(-1);
            }
        }
        if !c_api::fire_pins() || !c_api::transform_set() {
            STATE.pins_checked.set(-1);
        }
    }
    STATE.pins_checked.get() > 0
}

/// Entry i ours in its vtable (X4's function there swapped for ours); false when the swap refused.
pub fn install(i: usize) -> bool {
    if !c_api::entry_swap_in(i as u32) {
        return false;
    }
    STATE.entry_installed.set_at(i, 1);
    true
}

/// X4's functions back in every entry we hold (paim_uninstall).
pub fn uninstall() {
    for i in 0..ENTRIES {
        if STATE.entry_installed.at(i) != 0 && c_api::entry_swap_out(i as u32) {
            STATE.entry_installed.set_at(i, 0);
        }
    }
}
