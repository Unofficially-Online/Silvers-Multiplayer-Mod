//! X4's own player (the canonical one, the simulation's): the settings the four entity setters write.
use x4::Address;
use x4::data;

use super::c_api;
use super::rules_find::pointer_at;

/// The player's three setting bytes and the loadout level's bits; false without a player or when unreadable
/// (uifac_entity). A settings scope's own values come first (player_settings).
pub fn read(flags: &mut [u8; 3], loadout: &mut u32) -> bool {
    if c_api::settings_entity_own(flags, loadout) != 0 {
        return true; // a settings scope holds a slot's values in the fields: X4's own, saved
    }
    let global = x4::image::address_in(c_api::image_base(), data::universe::global::INSTANCE.rva);
    let Some(game) = pointer_at(global) else { return false };
    if game.is_null() {
        return false;
    }
    let Some(player) = pointer_at(game.offset(data::universe::PLAYER.offset)) else { return false };
    if player.is_null() {
        return false;
    }
    read_byte(player.offset(data::player::SHIPS_WAIT), &mut flags[0])
        && read_byte(player.offset(data::player::TAXI_WAITS), &mut flags[1])
        && read_byte(player.offset(data::player::TRADE_LOOP_CARGO_RESERVATION), &mut flags[2])
        && read_word(player.offset(data::player::GLOBAL_LOADOUT_LEVEL.offset), loadout)
}

/// One byte into `out` (C's read_local of 1).
fn read_byte(at: Address, out: &mut u8) -> bool {
    match at.read::<u8>() {
        Some(v) => {
            *out = v;
            true
        }
        None => false,
    }
}

/// Four bytes into `out` (C's read_local of 4; the loadout level's float bits).
fn read_word(at: Address, out: &mut u32) -> bool {
    match at.read::<u32>() {
        Some(v) => {
            *out = v;
            true
        }
        None => false,
    }
}
