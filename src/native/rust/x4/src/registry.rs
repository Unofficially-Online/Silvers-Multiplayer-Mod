//! X4's registry of live objects by runtime ID (its AutoIDMap): the lookup the gate's modules make.
use core::ffi::c_void;

use crate::address::Address;
use crate::call::{self, RegistryFind};
use crate::generated::Component;
use crate::generated::{universe_id, universe_id_map};
use crate::image;

/// The registry's own lookup mode the gate's C passes as Find's third argument.
pub const FIND_MODE_COMPONENT: u32 = universe_id_map::proposed::FIND_COMPONENT_FLAG;

/// The registry's map read through the guard (C's `read_local(X4P(MAP), &map, 8)`); None when unreadable or NULL.
pub fn map() -> Option<Address> {
    image::read_global::<Address>(&universe_id::global::MAP).filter(|map| !map.is_null())
}

/// The registry's map by a plain load, as X4's own code reads it (C's `*(unsigned char **)X4P(MAP)`); NULL before
/// X4 made it.
pub fn map_loaded() -> Address {
    image::load_global(&universe_id::global::MAP)
}

/// X4's Find(map, id, mode): the object with that runtime ID, None when there is none (no guard: as C's plain call).
pub fn find_in(map: Address, id: u64, mode: u32) -> Option<Component> {
    let find: RegistryFind = call::function(&universe_id_map::function::FIND);
    Component::from_ptr(find(map.as_c().cast::<c_void>(), id, mode).cast::<u8>())
}

/// The object with runtime ID `id` in the registry (the guarded map, then Find in component mode).
pub fn find(id: u64) -> Option<Component> {
    find_in(map()?, id, FIND_MODE_COMPONENT)
}
