//! The room a transporter's entities stand in, as X4's carry (0x445bf0) finds it: the nearest walkable room up to
//! the container, else the container's own room (a small ship's cockpit).
use x4::Address;
use x4::data::{class_id, component, container};
use x4::guard::{Filter, catch};

use super::types::CLIMB_LIMIT;

/// X4's own class test of a component (IsClass, vtable +0x11e8) under C's access-violation guard; false also when
/// it cannot be asked (pftr_is).
fn is(c: Address, class: u32) -> bool {
    let Some(object) = c.component() else { return false };
    matches!(catch(Filter::AccessViolation, || object.is_class_live(class as i32)), Ok(Some(true)))
}

/// The parent of `c` (+0x70), read guarded; None when it cannot be read.
fn parent_of(c: Address) -> Option<Address> {
    c.offset(component::PARENT.offset).read::<usize>().map(Address::new)
}

/// The room the entities of `transporter` stand in; null when none (pftr_room_of).
pub fn room_of(transporter: Address) -> Address {
    let mut container_at = transporter;
    let mut depth = 0;
    while !container_at.is_null() && !is(container_at, class_id::proposed::CONTAINER) {
        if depth >= CLIMB_LIMIT {
            return Address::NULL;
        }
        let Some(parent) = parent_of(container_at) else { return Address::NULL };
        container_at = parent;
        depth += 1;
    }
    if container_at.is_null() {
        return Address::NULL;
    }
    let mut c = transporter;
    let mut depth = 0;
    while !c.is_null() && c != container_at && depth < CLIMB_LIMIT {
        if is(c, class_id::proposed::ROOM) {
            return c;
        }
        let Some(parent) = parent_of(c) else { return Address::NULL };
        c = parent;
        depth += 1;
    }
    match container_at.offset(container::ROOM).read::<usize>().map(Address::new) {
        Some(room) if !room.is_null() && is(room, class_id::proposed::CONTROLROOM) => room,
        _ => Address::NULL,
    }
}
