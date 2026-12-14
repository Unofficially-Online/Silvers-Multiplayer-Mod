//! What a ship has: a pending engine-parameter refresh, and a bound controller of the listening class.
use x4::data::update_engine_parameters_event;
use x4::data::{controller, event_queue, event_queue_node, event_source, navigation_controller, positional};
use x4::{Address, Component, call, image};

use super::trees_walk::node_next;
use super::types::{CHAIN_STEPS, EVENTS_MAX, IsClassFn, NextFn};

/// A refresh pending on `ship`: Some(true) yes, Some(false) no, None unreadable (C's eev_pending: 1/0/-1).
pub fn refresh_pending(ship: Address) -> Option<bool> {
    let queue = ship.offset(event_source::QUEUE).read::<Address>()?;
    if queue == Address::NULL {
        return Some(false);
    }
    let count = queue.offset(event_queue::COUNT).read::<u64>().filter(|&count| count <= EVENTS_MAX)?;
    let mut node = Address::NULL;
    if count != 0 {
        node = queue.offset(event_queue::FIRST).read::<Address>()?;
    }
    let refresh = image::address(update_engine_parameters_event::global::VTABLE.rva);
    for i in 0..count {
        if node == Address::NULL || node == queue {
            return None;
        }
        let event = node.offset(event_queue_node::EVENT).read::<Address>().filter(|&e| e != Address::NULL)?;
        let vtable = event.read::<Address>()?;
        if vtable == refresh {
            return Some(true);
        }
        if i + 1 < count {
            // C's NULL from an unreadable link ends the next round at the check above.
            node = node_next(node).unwrap_or(Address::NULL);
        }
    }
    Some(false)
}

/// The ship's first controller of the refresh's listening class is bound to the ship (C's eev_bound).
pub fn controller_bound(ship: Address) -> bool {
    let Some(mut current) = ship.offset(positional::MOVEMENT_CONTROLLER).read::<Address>() else {
        return false;
    };
    for _ in 0..CHAIN_STEPS {
        let Some(object) = Component::from_ptr(current.value() as *const u8) else {
            return false;
        };
        // C reads the vtable guarded and calls its entries; an unreadable or NULL entry is "not bound" here.
        let Some(is_class) = call::vtable_entry::<IsClassFn>(object, controller::slot::IS_CLASS) else {
            return false;
        };
        let class = navigation_controller::CLASS_NAVIGATION_CONTROLLER as i32;
        if is_class(object.ptr().cast(), class) != 0 {
            return current.offset(controller::OBJECT).read::<Address>() == Some(ship);
        }
        let Some(next) = call::vtable_entry::<NextFn>(object, controller::slot::NEXT) else {
            return false;
        };
        current = Address::new(next(object.ptr().cast()) as usize);
    }
    false
}
