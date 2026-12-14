//! X4 lookups pilot_aim, pilot_bomb, pilot_attack and pilot_join_modules use too: an object by runtime ID, an
//! object's class by its vtable, whether a component is under a ship.
use x4::data::component;
use x4::{Address, image, registry};

use super::c_api;
use super::state::STATE;

/// Parents walked at most from a component up to its ship.
const PARENT_DEPTH: u32 = 16;

/// The object with that runtime ID, NULL for ID 0 or none (pfire_find; the tests' lookup when set).
pub fn find(runtime: u64) -> Address {
    if let Some(test) = STATE.tests.find.get() {
        return c_api::call_find_test(test, runtime);
    }
    if runtime == 0 {
        return Address::NULL;
    }
    registry::find(runtime).map_or(Address::NULL, Address::of)
}

/// The object's vtable is the one at that 9.00 RVA (pfire_is; NULL or unreadable: no).
pub fn is_class(object: Address, vtable_rva: u32) -> bool {
    !object.is_null() && object.read::<usize>() == Some(image::address(vtable_rva).value())
}

/// The component is the ship or one of its parts, at most 16 parents up (pfire_under).
pub fn under(component: Address, ship: Address) -> bool {
    let mut at = component;
    let mut depth = 0;
    while !at.is_null() && depth < PARENT_DEPTH {
        if at == ship {
            return true;
        }
        match at.offset(component::PARENT.offset).read::<Address>() {
            Some(parent) if parent != at => at = parent,
            _ => return false,
        }
        depth += 1;
    }
    false
}
