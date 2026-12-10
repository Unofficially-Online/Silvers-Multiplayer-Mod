//! The hot path of every Steering request, pathing workers included: whose request it is. Plain reads only; the
//! routed controller is set last at installation and cleared first.
use x4::Address;
use x4::data::player_controller::proposed::{ANGULAR_REQUESTS, LINEAR_REQUESTS};

use super::c_api;

/// The routed controller when `object` is one of its two request sub-objects, else NULL (pnat_request_owner).
pub fn owner(object: Address) -> Address {
    let controller = c_api::route_controller();
    if controller.is_null()
        || (object != controller.offset(LINEAR_REQUESTS) && object != controller.offset(ANGULAR_REQUESTS))
    {
        return Address::NULL;
    }
    controller
}
