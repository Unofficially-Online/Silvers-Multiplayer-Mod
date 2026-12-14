//! Reading X4's message manager, its sources map and the components it names: every read guarded, X4's
//! IsOfClass called through the object's own vtable as X4's rescan does.
use core::ffi::c_int;

use x4::data::{component, ui_message_manager as manager, x4_tree_node as node, zone};
use x4::{Address, Component};

use super::c_api;
use super::types::DEPTH;

/// X4's IsOfClass(`object`, `klass`) when the vtable and its entry read (both guarded): Some(answer), None when
/// either is unreadable or the entry NULL.
fn class_test(object: Component, klass: c_int) -> Option<bool> {
    let is_a = object.is_class_fn()?;
    Some(is_a(object.ptr().cast(), klass) != 0)
}

/// X4's walk in the rescan: the first zone among `p` and its parents; NULL none or unreadable (phz_zone_of).
pub fn zone_of(p: Address) -> Address {
    let mut at = p.component();
    let mut depth = 0;
    while let Some(object) = at {
        if depth >= DEPTH {
            break;
        }
        match class_test(object, zone::CLASS_ID) {
            None => return Address::NULL,
            Some(true) => return Address::of(object),
            Some(false) => {}
        }
        // An unreadable parent and a NULL parent both end the walk with NULL, as C's.
        at = object.parent();
        depth += 1;
    }
    Address::NULL
}

/// A component of class `klass` (X4's IsOfClass); false NULL or unreadable (phz_is).
pub fn is_class(object: Address, klass: c_int) -> bool {
    object.component().and_then(|object| class_test(object, klass)).unwrap_or(false)
}

/// The child pointer of a map node at `field`; None unreadable.
fn link(at: Address, field: usize) -> Option<Address> {
    at.offset(field).read::<Address>()
}

/// The next node of the map, as X4's player setter 0xaea500 walks it; NULL unreadable or past the walk's bound
/// (phz_next).
pub fn next(mut at_node: Address) -> Address {
    let Some(mut at) = link(at_node, node::RIGHT) else {
        return Address::NULL;
    };
    if !at.is_null() {
        for _ in 0..DEPTH {
            let Some(left) = link(at, node::LEFT) else {
                return Address::NULL;
            };
            if left.is_null() {
                return at;
            }
            at = left;
        }
        return Address::NULL;
    }
    let mut up = match link(at_node, node::PARENT) {
        Some(up) if !up.is_null() => up,
        _ => return Address::NULL,
    };
    for _ in 0..DEPTH {
        let Some(left) = link(up, node::LEFT) else {
            return Address::NULL;
        };
        if left == at_node {
            return up;
        }
        at_node = up;
        up = match link(at_node, node::PARENT) {
            Some(up) if !up.is_null() => up,
            _ => return Address::NULL,
        };
    }
    Address::NULL
}

/// A component's runtime ID; 0 NULL or unreadable (phz_id).
pub fn id(object: Address) -> u64 {
    object.component().and_then(|object| object.get(component::RUNTIME_ID)).unwrap_or(0)
}

/// The manager as read through the place pins keep (C's read_local of phz_manager_at); None unreadable or no place.
pub fn manager() -> Option<Address> {
    let at = c_api::manager_at();
    if at.is_null() {
        return None;
    }
    at.read::<Address>()
}

/// The manager's player field (guarded); None unreadable.
pub fn player_of(manager_object: Address) -> Option<Address> {
    manager_object.offset(manager::proposed::PLAYER).read::<Address>()
}

/// The manager's player, NULL none or unreadable (phz_manager_player).
pub fn manager_player() -> Address {
    match manager() {
        Some(manager_object) if !manager_object.is_null() => {
            player_of(manager_object).unwrap_or(Address::NULL)
        }
        _ => Address::NULL,
    }
}
