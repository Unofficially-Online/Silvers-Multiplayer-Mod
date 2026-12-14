//! Whose head: this client's own slot, the slot a PlayerController belongs to, and whose head X4 makes now.
use x4::data::positional;
use x4::{Address, os};

use super::c_api;
use super::state::STATE;

/// This client's own slot: a C test's, else the capture slot, else 1 (hown_own).
pub fn own() -> u32 {
    let test = STATE.own_test.get();
    if test != 0 {
        return test;
    }
    let capture = c_api::capture_slot();
    if capture != 0 { capture } else { 1 }
}

/// The slot whose PlayerController `controller` is: 1 X4's own player's (the controller of slot 1's ship), k a
/// slot's, 0 none (hown_slot_of).
pub fn slot_of(controller: Address) -> u32 {
    let ship = if c_api::slot_count() >= 1 { c_api::canonical_ship() } else { Address::new(0) };
    if controller.is_null() {
        return 0;
    }
    if !ship.is_null()
        && ship.offset(positional::MOVEMENT_CONTROLLER).read::<Address>().is_some_and(|c1| c1 == controller)
    {
        return 1;
    }
    c_api::slot_of_controller(controller)
}

/// Whose head X4 makes now: the frame thread's open slot scope, else the controller's slot, else X4's own
/// player's (hown_maker).
pub fn maker(controller: Address) -> u32 {
    let scope = if os::thread_id() == c_api::ui_thread() { c_api::scope_slot() } else { 0 };
    let of = c_api::slot_of_controller(controller);
    if scope != 0 {
        scope
    } else if of != 0 {
        of
    } else {
        1
    }
}
