//! The step's answer from where this client's player is: muted in a join's catch-up and away from player 1's
//! sector, played in it, not decided without a seat, a ship or a sector.
use x4::data::component;
use x4::{Address, Component};

use super::c_api;
use super::state::STATE;
use super::types::SECTOR_DEPTH;

/// The class-0x58 (sector) ancestor of an object, itself included; None when there is none (C: spl_sector_of).
pub fn sector_of(object: Option<Component>) -> Option<Component> {
    let mut at = object;
    for _ in 0..SECTOR_DEPTH {
        let here = at?;
        // C: a guarded read of the vtable and of its IsClass entry, None for either NULL, then the call.
        if !here.is_class(component::CLASS_SECTOR as i32)? {
            at = here.get(component::PARENT);
            continue;
        }
        return Some(here);
    }
    None
}

/// 1 mute, 0 play, -1 unknown (keep) (C: spl_want).
pub fn want() -> i32 {
    let answer = &STATE.answer;
    if c_api::catching_up() {
        answer.catchup.bump();
        return 1;
    }
    let slot = c_api::own_slot();
    if !(2..=c_api::SLOTS).contains(&slot) {
        return 0;
    }
    if !c_api::slot_seated(slot) || c_api::slot_walking(slot) {
        answer.unknown.bump();
        return -1;
    }
    let (Some(ship), Some(player1)) = (c_api::slot_ship(slot), c_api::player1()) else {
        answer.unknown.bump();
        return -1;
    };
    let mine = sector_of(Some(ship));
    let theirs = sector_of(Some(player1));
    let (Some(mine), Some(theirs)) = (mine, theirs) else {
        answer.unknown.bump();
        return -1;
    };
    if Address::of(mine) != Address::of(theirs) {
        answer.far.bump();
        return 1;
    }
    answer.near.bump();
    0
}
