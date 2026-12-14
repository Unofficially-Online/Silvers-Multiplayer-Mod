//! Ships, highways and slots as X4 holds them: a ship's runtime ID, the highway an object is in, whether a ship is
//! in a highway, and which player slot 2..N a ship is seated in. Guarded reads, as C reads them.
use x4::Address;
use x4::data::{component, highway};

use super::c_api::{PLAYER_SLOTS, seated_ship};
use super::state::STATE;
use super::types::DEPTH;

/// The object's runtime ID; 0 for NULL or unreadable.
pub fn read_id(object: Address) -> u64 {
    if object.is_null() {
        return 0;
    }
    object.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}

/// The first U::Highway at `object` or up its parents (at most DEPTH); None for none or unreadable.
pub fn find_highway(object: Address) -> Option<Address> {
    let highway_vtable = STATE.functions.get().highway_vt();
    let mut at = object;
    let mut depth = 0;
    while !at.is_null() && depth < DEPTH {
        let vtable = at.read::<usize>()?;
        if vtable == highway_vtable {
            return Some(at);
        }
        at = at.offset(component::PARENT.offset).read::<Address>()?;
        depth += 1;
    }
    None
}

/// The ship is in the highway: its parent is the highway or the highway's scene.
pub fn is_in_highway(ship: Address, highway_object: Address) -> bool {
    if ship.is_null() || highway_object.is_null() {
        return false;
    }
    let Some(parent) = ship.offset(component::PARENT.offset).read::<Address>() else {
        return false;
    };
    if parent.is_null() {
        return false;
    }
    parent == highway_object
        || highway_object
            .offset(highway::SCENE)
            .read::<Address>()
            .is_some_and(|scene| !scene.is_null() && parent == scene)
}

/// The player slot 2..N the ship is seated in, 0 none.
pub fn find_slot(ship: Address) -> u32 {
    if ship.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS).find(|&k| seated_ship(k) == ship).unwrap_or(0)
}
