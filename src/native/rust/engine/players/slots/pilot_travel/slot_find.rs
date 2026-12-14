//! Whose ship: the slot 2..N whose seated ship it is, and that slot player's activity.
use x4::{Address, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// Slot k's seated ship (the tests', else its ship when seated), NULL when none (ptrv_seated_ship).
pub fn seated_ship(k: u32) -> Address {
    if let Some(test) = STATE.tests.slot_ship.get() {
        return c_api::call_ship_test(test, k);
    }
    if c_api::slot_seated(k) == 0 {
        return Address::NULL;
    }
    c_api::slot_ship(k)
}

/// The slot 2..N whose seated ship this is, 0 when none (ptrv_slot_of).
pub fn slot_of(ship: Address) -> u32 {
    if ship.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS as u32).find(|&k| seated_ship(k) == ship).unwrap_or(0)
}

/// Slot k's player's activity (X4's int; 0 when no player or unreadable) (ptrv_activity).
pub fn activity(k: u32) -> i32 {
    let player = c_api::slot_player(k);
    if player.is_null() {
        return 0;
    }
    player.offset(data::player::ACTIVITY).read::<i32>().unwrap_or(0)
}
