//! (1) X4's pathing authority predicate, entered through our patch: a slot 2..N controller is answered from its
//! snapshot, the routed controller always has authority while live, any other gets X4's own answer re-stated.
use x4::Address;

use super::c_api::*;
use super::player_read::is_live;
use super::types::{AUTOPILOT, FLIGHT, HIGHWAY};
use super::{load_byte, read_ship};

/// pnat_authority_stock(controller): X4's predicate re-stated: autopilot, or no flight control with assist outside
/// a highway, or a ship whose flag byte is clear (an unreadable ship: authority).
pub fn stock(controller: Address) -> u8 {
    if x4::image::load_value_in::<u64>(base(), &AUTOPILOT) != 0 {
        return 1;
    }
    if load_byte(&FLIGHT) == 0 && assist_of(controller) != 0 && load_byte(&HIGHWAY) == 0 {
        return 1;
    }
    let flag = match read_ship(controller) {
        Some(ship) if !ship.is_null() => ship_flag_at(ship).read::<u8>(),
        _ => None,
    };
    match flag {
        Some(flag) => u8::from(flag == 0),
        None => 1,
    }
}

/// pnat_authority(controller): what X4 asks through the patch: a slot 2..N controller first, then the routed one
/// (counted, and counted again when X4's own answer would hand motion over), then X4's answer.
pub fn resolve(controller: Address) -> u8 {
    let mut answer = 0u8;
    if slots_authority(controller, &mut answer) {
        return answer;
    }
    if !controller.is_null() && controller == route_controller() && is_live() {
        count_auth_routed();
        if stock(controller) == 0 {
            count_auth_override(); // the stock answer would hand motion over
        }
        return 1;
    }
    count_auth_natural();
    stock(controller)
}

/// pnat_assist_of(controller): the controller's flight assist (its vtable slot 49, argument 0).
pub fn assist_of(controller: Address) -> u8 {
    assist_call(controller)
}
