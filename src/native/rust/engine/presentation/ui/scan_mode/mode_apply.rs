//! A slot's scan mode at its replay of the tick (slots 2..N; player 1 has md/modes.xml): the deep scan stepped,
//! and the mode ended when the slot's player left the ship it was started in.
use x4::data::player;

use super::c_api;
use super::mode_read::activity_scan;
use super::scan_apply::scan_step;

/// Slot k's step at `now`, inside its scope; answers 1 as C (C: scm_frame_slot).
pub fn frame_slot(k: u32, now: f64) -> i32 {
    if !c_api::armed() || !(2..=c_api::PLAYER_SLOTS).contains(&k) {
        return 1;
    }
    let player_object = c_api::slot_record_player(k);
    if !player_object.is_null() {
        scan_step(player_object, now);
    }
    super::hud_apply::edges(k, c_api::slot_record_player(k), c_api::hud_ship_c(k), now);
    let player_object = c_api::slot_record_player(k);
    if player_object.is_null()
        || player_object.offset(player::ACTIVITY).read::<i32>() != Some(activity_scan())
    {
        c_api::set_ship(k, 0);
        return 1;
    }
    if c_api::ship(k) == 0 {
        c_api::set_ship(k, c_api::slot_runtime(k)); // a joiner: the mode came with the world
    }
    let runtime = c_api::slot_runtime(k);
    if !c_api::slot_walking(k) && runtime != 0 && runtime == c_api::ship(k) {
        return 1;
    }
    c_api::slot_activity_off(k);
    c_api::set_ship(k, 0);
    c_api::left_bump();
    1
}
