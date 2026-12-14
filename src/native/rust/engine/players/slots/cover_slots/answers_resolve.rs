//! The readers' answers for a given player: X4's IsPlayerCoverable (Controllable slot 723) and
//! CanPlayerActivateCoverAbility restated with the player as a parameter.
use x4::{Address, data, image};

use super::c_api;
use super::types::{BLACKBOARD_DEPTH, COOLDOWN_SET_ABOVE};

/// Slot 723 of a controllable for a given player: the controllable's defaults allow the player's cover, or the
/// player's ability table names it (pcov_coverable_for).
pub fn coverable_for(player: Address, controllable: Address) -> u8 {
    let defaults =
        c_api::x4_ctrl_defaults(controllable.offset(data::component::MACRO).load_plain::<Address>());
    if !defaults.is_null() {
        let allowed =
            defaults.offset(data::controllable_defaults::proposed::PLAYER_COVER_ALLOWED).read::<u8>();
        if allowed.is_some_and(|allowed| allowed != 0) {
            return 1;
        }
    }
    u8::from(!c_api::x4_ability(player, controllable).is_null())
}

/// The blackboard entry at the cooldown key, or the tree's header when none (X4's lower-bound walk of the
/// player's blackboard, at most 64 steps).
fn find_cooldown(header: Address, key: u64) -> Address {
    let mut node = header.offset(data::blackboard::proposed::NODE_LEFT).load_plain::<Address>();
    let mut found = header;
    let mut depth = 0;
    while !node.is_null() && depth < BLACKBOARD_DEPTH {
        let at = node.offset(data::blackboard::proposed::NODE_KEY).load_plain::<u64>();
        if at < key {
            node = node.offset(data::blackboard::proposed::NODE_RIGHT).load_plain::<Address>();
        } else {
            found = node;
            node = node.offset(data::blackboard::proposed::NODE_LEFT).load_plain::<Address>();
        }
        depth += 1;
    }
    found
}

/// C's `a > b` of two doubles (false when either is a NaN).
fn above(a: f64, b: f64) -> bool {
    a.partial_cmp(&b) == Some(core::cmp::Ordering::Greater)
}

/// CanPlayerActivateCoverAbility (0x177680) for a given player: no cooldown time on its blackboard, or that time
/// passed (pcov_can_for).
pub fn can_for(player: Address, now: f64) -> u8 {
    let key_at = image::address_in(c_api::base(), data::blackboard::global::KEY_PLAYER_COVER_COOLDOWN.rva);
    let Some(key) = key_at.read::<u64>() else { return 1 };
    let header = player.offset(data::entity::BLACKBOARD);
    let found = find_cooldown(header, key);
    if found == header || key < found.offset(data::blackboard::proposed::NODE_KEY).load_plain::<u64>() {
        return 1;
    }
    let value = found.offset(data::blackboard::proposed::NODE_VALUE).load_plain::<Address>();
    if value.is_null() {
        return 1;
    }
    let Some(kind) = value.offset(data::blackboard_value::proposed::KIND).read::<i32>() else { return 1 };
    if kind != data::blackboard::proposed::VALUE_KIND_TIME as i32 {
        return 1;
    }
    let Some(time) = value.offset(data::blackboard_value::proposed::TIME).read::<f64>() else { return 1 };
    if !above(time, COOLDOWN_SET_ABOVE) {
        return 1;
    }
    u8::from(!above(time, now))
}
