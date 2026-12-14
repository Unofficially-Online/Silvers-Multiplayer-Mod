//! Secondary posts: slot k's click on a gunner, engineering, navigation, comms or defence post sits it there as X4
//! does for its own player (no take, no controller, as at a docked seat), on its own ship or aboard another of its
//! faction's ships.
use x4::Address;
use x4::data::{first_person_controller, player, walking_bank};

use super::at;
use super::c_api;
use super::state::{STATE, bump, slot};

/// The seat at a post: control position, FPC seated, first person off, the walk over, docked and checked
/// (pfslot_sit_post's and pfslot_sit_post_aboard's common writes, in C's order).
fn seat_at_post(k: u32, position: i32) {
    let walk = slot(k);
    c_api::slot_player(k).offset(player::CONTROL_POSITION).store_plain(position);
    walk.fpc.get().offset(first_person_controller::SEATED).store_plain::<u8>(1);
    at(walking_bank::global::FIRST_PERSON.rva).store_plain::<u8>(0);
    c_api::slot_player(k).offset(player::proposed::FIRST_PERSON_CONTROLS).store_plain::<u8>(0);
    walk.walking.set(0);
    c_api::set_slot_walking(k, 0);
    c_api::set_slot_docked(k, 1);
    c_api::set_slot_dock_checked(k, 1);
    c_api::set_slot_at_post(k, position);
}

/// A post of slot k's own ship: P_k under its seat's room again (no walk back), then seated there
/// (pfslot_sit_post).
pub fn sit_post(k: u32, position: i32) -> bool {
    c_api::body_walk_home(k);
    seat_at_post(k, position);
    bump(&slot(k).sat);
    bump(&STATE.post_sits);
    true
}

/// A post of another ship of slot k's faction: P_k stays in the room it walked to, the seat records the ship
/// (pfslot_sit_post_aboard).
pub fn sit_post_aboard(k: u32, position: i32, ship: Address) -> bool {
    seat_at_post(k, position);
    c_api::set_slot_aboard(k, ship);
    bump(&slot(k).sat);
    bump(&STATE.post_sits);
    bump(&STATE.aboard_sits);
    true
}
