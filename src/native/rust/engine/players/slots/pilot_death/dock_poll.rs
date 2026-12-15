//! The dock poll and the pair of callers of the suit entry.
use x4::c::flag;
use x4::data::{component, docking_bay, player, ship};
use x4::guard::{Filter, catch};
use x4::{Address, image};

use super::c_api;

/// Verify the two dock queries, player step and flight gate before changing either entry call.
pub fn pins() {
    let ready = !c_api::native_base().is_null()
        && c_api::docked_pin() != 0
        && c_api::arrived_pin() != 0
        && c_api::dock_step_pin() != 0
        && c_api::dock_gate_pin() != 0;
    c_api::poll_set(flag(ready));
}

/// Advance the player's dock step only after arrival at a dock outside state six.
fn step(k: u32) {
    let at = image::address_in(c_api::native_base(), ship::proposed::function::DOCK.rva);
    let docked: extern "C" fn(Address, *mut Address) -> Address = at.as_c_fn().expect("ship dock");
    let mut dock = Address::NULL;
    docked(c_api::dock_ship(k), &mut dock);
    if dock.is_null() || dock.offset(docking_bay::STATE).read::<i32>().is_none_or(|state| state == 6) {
        return;
    }
    let at = image::address_in(c_api::native_base(), ship::proposed::function::DOCK_ARRIVED.rva);
    let arrived: extern "C" fn(Address) -> u8 = at.as_c_fn().expect("dock arrival");
    if arrived(c_api::dock_ship(k)) != 0 {
        let at = image::address_in(c_api::native_base(), player::proposed::function::DOCK_STEP.rva);
        let advance: extern "C" fn(Address) = at.as_c_fn().expect("dock step");
        advance(c_api::slot_player(k));
        c_api::poll_entered_add();
    }
}

/// Poll only while flight control is off. An access violation disarms subsequent polls.
pub fn poll(k: u32) {
    if c_api::poll_on() == 0
        || c_api::enter_installed() == 0
        || c_api::seated(k) == 0
        || c_api::dock_ship(k).is_null()
        || c_api::slot_player(k).is_null()
        || c_api::dock_flight() != 0
    {
        return;
    }
    c_api::polls_add();
    if catch(Filter::AccessViolation, || step(k)).is_err() {
        c_api::poll_set(0);
    }
}

/// Publish the pair only after the key site succeeds. The connection lookup has its own pin.
pub fn install() {
    if c_api::enter_installed() != 0 || c_api::page().is_null() || c_api::enter_pin() == 0 {
        return;
    }
    let find = if c_api::connection_pin() != 0 {
        image::address_in(c_api::native_base(), component::proposed::function::CONNECTIONS_FIND.rva)
    } else {
        Address::NULL
    };
    c_api::entry_find_set(find);
    if c_api::entry_frame_patch() == 0 {
        return;
    }
    if c_api::entry_key_patch() == 0 {
        c_api::entry_frame_restore();
        return;
    }
    c_api::enter_set(1);
}

/// The key site is restored only after the frame site.
pub fn restore() {
    if c_api::enter_installed() != 0 && c_api::entry_frame_restore() != 0 && c_api::entry_key_restore() != 0 {
        c_api::enter_set(0);
    }
}
