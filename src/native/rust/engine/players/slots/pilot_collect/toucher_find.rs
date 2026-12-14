//! Which slot's ship touched a thing (pkup_slot_of): the toucher and its parents up to the ship, matched against
//! the seated slots 2..N; player 1's ship is X4's own.
use x4::{Address, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::types::{DEPTH, KINDS};

/// Player 1's occupied ship as pkup_fn.occupied answers it (NULL when player 1 or the function is missing).
pub fn first_ship() -> Address {
    let player1 = c_api::player1();
    if !player1.is_null() && c_api::occupied_set() {
        return c_api::occupied_of(player1);
    }
    Address::NULL
}

/// The seated, not walking slot 2..N whose ship is `ship` (0: none).
fn slot_with_ship(ship: Address) -> u32 {
    for k in 2..=PLAYER_SLOTS as u32 {
        if c_api::slot_seated(k)
            && !c_api::slot_walking(k)
            && !c_api::slot_player(k).is_null()
            && c_api::slot_ship(k) == ship
        {
            return k;
        }
    }
    0
}

/// The slot whose ship touched `object` (0: none, or X4's own player's, whom X4 serves itself).
pub fn slot_of(kind: u32, object: Address, other: Address, toucher: Address) -> u32 {
    if !c_api::on()
        || kind as usize >= KINDS
        || object.is_null()
        || object != other
        || toucher.is_null()
        || c_api::scope_slot() != 0
        || c_api::present_open()
    {
        return 0;
    }
    let first = first_ship();
    let mut toucher = toucher;
    let mut found = 0;
    let mut depth = 0;
    while !toucher.is_null() && depth < DEPTH && found == 0 {
        if toucher == first {
            return 0;
        }
        found = slot_with_ship(toucher);
        if found == 0 {
            match toucher.offset(data::component::PARENT.offset).read::<Address>() {
                Some(parent) => toucher = parent,
                None => return 0,
            }
        }
        depth += 1;
    }
    if found == 0 || !c_api::kind_ship(kind) {
        return found;
    }
    if is_deployable_ship(object) { found } else { 0 }
}

/// A touched ship is one of the deployable kind (X4's branch asks the same: its macro's data's kind).
fn is_deployable_ship(object: Address) -> bool {
    if !c_api::ship_data_set() {
        return false;
    }
    let Some(macro_) = object.offset(data::component::MACRO).read::<Address>() else { return false };
    if macro_.is_null() {
        return false;
    }
    let ship_data = c_api::ship_data(macro_);
    if ship_data.is_null() {
        return false;
    }
    let Some(kind) = ship_data.offset(data::ship_macro_data::proposed::KIND).read::<i32>() else {
        return false;
    };
    kind == data::ship_macro_data::proposed::KIND_DEPLOYABLE as i32
}
