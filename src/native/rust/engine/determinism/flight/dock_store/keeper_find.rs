//! For whom a docked ship stays: the first pilot slot whose player is aboard it, stands on foot on its pad, or
//! (in the pad searches) flew it last (C: dks_player, dks_fpc, dks_id, dks_in, dks_on_pad, dks_flew, dks_keeper).
use x4::Address;
use x4::data::{area, component, first_person_controller, player};

use super::c_api;
use super::types::{ABOARD, DEPTH, LAST, PAD};

/// An object's ID (0 when there is none or it is unreadable).
fn id_of(object: Address) -> u64 {
    if object.is_null() {
        return 0;
    }
    object.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}

/// Player `k` is in the ship: the ship is one of its parents, at most DEPTH up.
fn aboard(k: u32, ship: Address) -> bool {
    let mut at = c_api::player(k);
    let mut depth = 0;
    while !at.is_null() && depth < DEPTH {
        let Some(parent) = at.offset(component::PARENT.offset).read::<Address>() else {
            return false;
        };
        at = parent;
        if at == ship {
            return true;
        }
        depth += 1;
    }
    false
}

/// Player `k` (2 and up) stands on foot on the pad the ship stands on, an area that moves what stands on it.
fn on_pad(k: u32, ship: Address) -> bool {
    let fpc = c_api::walker(k);
    if fpc.is_null() {
        return false;
    }
    let Some(bay) = ship.offset(component::PARENT.offset).read::<Address>() else {
        return false;
    };
    if bay.is_null() {
        return false;
    }
    let Some(floor) = fpc.offset(first_person_controller::FLOOR_COMPONENT_ID).read::<u64>() else {
        return false;
    };
    if floor == 0 || floor != id_of(bay) {
        return false;
    }
    let Some(part) = fpc.offset(first_person_controller::FLOOR_PART).read::<Address>() else {
        return false;
    };
    if part.is_null() {
        return false;
    }
    part.offset(area::proposed::FLAGS)
        .read::<u8>()
        .is_some_and(|flags| u32::from(flags) & area::proposed::FLAG_MOVES_OCCUPANTS != 0)
}

/// Player `k` flew the ship with ID `ship` last (its own record, or for slots 2 and up the slot's seated ship).
fn flew(k: u32, ship: u64) -> bool {
    let at = c_api::player(k);
    if ship == 0 || at.is_null() {
        return false;
    }
    if at.offset(player::LAST_CONTROLLED_SHIP_ID).read::<u64>() == Some(ship) {
        return true;
    }
    k >= 2 && !c_api::slot_ship(k).is_null() && c_api::slot_runtime(k) == ship
}

/// The pilot slot the ship stays for and why; None when it may go (`pick`: a pad search, which also keeps the ship
/// a player flew last).
pub fn keeper(ship: Address, pick: bool) -> Option<(u32, u32)> {
    let id = id_of(ship);
    for k in 1..=c_api::pilot_slots() {
        if aboard(k, ship) {
            return Some((k, ABOARD));
        }
        if on_pad(k, ship) {
            return Some((k, PAD));
        }
        if pick && flew(k, id) {
            return Some((k, LAST));
        }
    }
    None
}
