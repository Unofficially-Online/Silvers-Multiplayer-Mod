//! The room a transporter's entities stand in, as X4's carry (0x445bf0) finds it: the nearest walkable room up to
//! the container; else the walkable room among the children of the nearest part below the container that has
//! one (a docking bay's own dock area); else the container's own room, only a ship's (a small ship's cockpit).
use x4::Address;
use x4::data::{class_id, component, component_children, component_children_block, container};
use x4::guard::{Filter, catch};

use super::types::CLIMB_LIMIT;

/// Blocks of a parent's child table read at most (C's PSLOT_KIDS_BUCKETS).
const KIDS_BLOCKS: usize = 256;
/// Child pointers of one block read at most (C's PSLOT_KIDS_PER_BUCKET).
const KIDS_PER_BLOCK: usize = 4096;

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

/// The walkable room among the direct children of `parent` (its child table), the lowest runtime ID when there
/// are several (the same on every PC); null when none or nothing can be read (pftr_kid_room). Bounded reads.
fn kid_room(parent: Address) -> Address {
    let block_size = component_children::proposed::BLOCK_SIZE as usize;
    let word = size_of::<Address>();
    let Some(table) = parent.offset(component::CHILDREN).read::<Address>().filter(|t| !t.is_null()) else {
        return Address::NULL;
    };
    let (Some(begin), Some(end)) = (
        table.offset(component_children::proposed::BLOCKS_BEGIN.offset).read::<Address>(),
        table.offset(component_children::proposed::BLOCKS_END.offset).read::<Address>(),
    ) else {
        return Address::NULL;
    };
    if begin.is_null() || end < begin {
        return Address::NULL;
    }
    let bytes = end.value() - begin.value();
    if bytes % block_size != 0 || bytes / block_size > KIDS_BLOCKS {
        return Address::NULL;
    }
    let mut best = Address::NULL;
    let mut best_id = 0u64;
    for b in 0..bytes / block_size {
        let block = begin.offset(b * block_size);
        let (Some(at), Some(last)) = (
            block.offset(component_children_block::proposed::BEGIN.offset).read::<Address>(),
            block.offset(component_children_block::proposed::END.offset).read::<Address>(),
        ) else {
            continue;
        };
        if at.is_null() || last < at {
            continue;
        }
        let span = last.value() - at.value();
        if span % word != 0 || span / word > KIDS_PER_BLOCK {
            continue;
        }
        for i in 0..span / word {
            let Some(kid) = at.offset(i * word).read::<Address>().filter(|k| !k.is_null()) else { continue };
            if !is(kid, class_id::proposed::ROOM) {
                continue;
            }
            let Some(id) = kid.offset(component::RUNTIME_ID.offset).read::<u64>() else { continue };
            if best.is_null() || id < best_id {
                best = kid;
                best_id = id;
            }
        }
    }
    best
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
    // No room above (a dock area's docking bay hangs straight under the dock area's module): the walkable room
    // of the nearest part below the container that has one among its children, the bay's own dock area.
    let mut c = transporter;
    let mut depth = 0;
    while !c.is_null() && c != container_at && depth < CLIMB_LIMIT {
        let room = kid_room(c);
        if !room.is_null() {
            return room;
        }
        let Some(parent) = parent_of(c) else { return Address::NULL };
        c = parent;
        depth += 1;
    }
    // Only a ship's own room (a small ship's cockpit). A station's is its control room in another module:
    // the bay's place in that room put a second player in the air of the station's other part (live, 0.27.1).
    // None: the carry refuses the trip.
    if !is(container_at, class_id::proposed::SHIP) {
        return Address::NULL;
    }
    match container_at.offset(container::ROOM).read::<usize>().map(Address::new) {
        Some(room) if !room.is_null() && is(room, class_id::proposed::CONTROLROOM) => room,
        _ => Address::NULL,
    }
}
