//! Slot k's scope for X4's routine, opened and closed as pilot_death's place forward does.
use x4::{Address, data, os};

use super::c_api;
use super::state::STATE;

/// Opens slot k's scope: refused inside another scope, under the presentation's scope, off the UI thread, or
/// when the player's parent is not the slot's place (the scope's end would refuse it); true opened (ptrv_enter).
pub fn enter(k: u32) -> bool {
    if let Some(test) = STATE.tests.enter.get() {
        return c_api::call_enter_test(test, k) != 0;
    }
    if c_api::scope_slot() != 0 || c_api::present_open() != 0 || os::thread_id() != c_api::ui_thread() {
        return false;
    }
    let parent = c_api::slot_player(k).offset(data::component::PARENT.offset).read::<Address>();
    match parent {
        Some(parent) if parent == c_api::slot_place(k) => c_api::slot_enter(k) != 0,
        _ => false,
    }
}

/// Closes slot k's scope (the tests', else pilot_slots') (ptrv_leave).
pub fn leave(k: u32) {
    match STATE.tests.leave.get() {
        Some(test) => c_api::call_leave_test(test, k),
        None => {
            c_api::slot_leave(k);
        }
    }
}
