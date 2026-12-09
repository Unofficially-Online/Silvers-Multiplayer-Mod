//! Which fixture ship a navigation controller belongs to.
use x4::Address;
use x4::data::{component, positional};

use super::c_api;
use super::types::ACTOR_CAPACITY;

/// The slot number (1-based) of the fixture ship whose movement controller is `controller`: its component is
/// in the slot, still carries the slot's runtime ID and points at this controller; 0 none (C's loop in nav_move).
pub fn actor_find(controller: Address) -> u32 {
    for i in 0..ACTOR_CAPACITY {
        let slot = i as u32;
        let object = c_api::actor_component(slot);
        if object.is_null() {
            continue;
        }
        let Some(id) = object.offset(component::RUNTIME_ID.offset).read::<u64>() else {
            continue;
        };
        if id != c_api::actor_id(slot) {
            continue;
        }
        let Some(found) = object.offset(positional::MOVEMENT_CONTROLLER).read::<usize>() else {
            continue;
        };
        if found == controller.value() {
            return slot + 1;
        }
    }
    0
}
