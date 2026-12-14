//! Whether a slot's player is in the long-range scan mode, and X4's own test of whether a player may scan
//! now.
use x4::Address;
use x4::data::player;

use super::c_api;
use super::types::PLAYER_SLOTS;

/// The player's activity is the long-range scan mode (activity 2, unverified); false when unreadable.
pub fn in_scan_mode(player_object: Address) -> bool {
    player_object.offset(player::ACTIVITY).read::<i32>()
        == Some(player::proposed::ACTIVITY_LONG_RANGE_SCAN as i32)
}

/// Slot `slot`'s player is in the mode (pilot_fire and pilot_bomb launch no missiles then) (C: scl_mode_on).
pub fn mode_on(slot: u32) -> bool {
    if !c_api::armed() || !(1..=PLAYER_SLOTS).contains(&slot) {
        return false;
    }
    let player_object = c_api::slot_player(slot);
    !player_object.is_null() && in_scan_mode(player_object)
}

/// X4's own test that this player can scan now: in control of the ship it sits in, the ship's scanner
/// (C: scl_may_start).
pub fn may_start(player_object: Address) -> bool {
    if !c_api::armed() || player_object.is_null() || !c_api::can_set() {
        return false;
    }
    let argument = c_api::can_argument_slot().read::<usize>();
    let Some(argument) = argument else {
        return false;
    };
    c_api::can(player_object, Address::new(argument))
}
