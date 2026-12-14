//! Whether a slot's player is in X4's scan mode (its activity).
use x4::data::player;

use super::c_api;

/// Slot `slot`'s player is in the scan activity, the mode armed (C: scm_mode_on).
pub fn mode_on(slot: u32) -> bool {
    let player = if c_api::armed() && (1..=c_api::PLAYER_SLOTS).contains(&slot) {
        c_api::slot_player(slot)
    } else {
        x4::Address::new(0)
    };
    !player.is_null()
        && player.offset(player::ACTIVITY).read::<i32>().is_some_and(|activity| activity == activity_scan())
}

/// X4's scan activity as an int (C: SCM_SCAN).
pub fn activity_scan() -> i32 {
    player::proposed::ACTIVITY_SCAN as i32
}
