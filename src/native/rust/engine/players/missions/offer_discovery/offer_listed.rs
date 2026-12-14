//! The hooked entry and X4's answer without changes (C: ofd_player, ofd_listed, ofd_dispatch, ofd_entry).
use x4::{Address, image, os};

use super::c_api;
use super::types::{
    ENTRY_PLACE, ENTRY_VALID, FLAG, IS_CLASS, MEMORY, MEMORY_HAS, PLACE_CLASS, PLAYER, UNIVERSE,
};

/// X4's player as the routine reads it: the universe's player; null when a read fails.
pub fn player() -> Address {
    let mut universe = Address::NULL;
    let mut player = Address::NULL;
    if !c_api::read_local(Address::new(image::p(UNIVERSE) as usize), &mut universe)
        || universe.is_null()
        || !c_api::read_local(universe.offset(PLAYER), &mut player)
    {
        return Address::NULL;
    }
    player
}

/// The place's class test passes, or the entry has no place (C reads the place, its vtable and IsClass; a failed
/// read there refuses the entry).
fn place_allows(entry: Address) -> bool {
    let mut place = Address::NULL;
    if !c_api::read_local(entry.offset(ENTRY_PLACE), &mut place) || place.is_null() {
        return true;
    }
    let mut vtable = Address::NULL;
    let mut is_class = Address::NULL;
    if !c_api::read_local(place, &mut vtable)
        || vtable.is_null()
        || !c_api::read_local(vtable.offset(IS_CLASS), &mut is_class)
        || is_class.is_null()
    {
        return false;
    }
    let mut flag: u8 = 0;
    if c_api::call_is_class(is_class, place, PLACE_CLASS) != 0
        && (!c_api::read_local(place.offset(FLAG), &mut flag) || flag == 0)
    {
        return false;
    }
    true
}

/// The player's offer memory has the entry's offer (C's memory vtable `has`; false when a read fails).
fn remembered(player: Address, entry: Address) -> bool {
    let memory = player.offset(MEMORY);
    let mut vtable = Address::NULL;
    let mut has = Address::NULL;
    let mut id: u64 = 0;
    c_api::read_local(memory, &mut vtable)
        && !vtable.is_null()
        && c_api::read_local(vtable.offset(MEMORY_HAS), &mut has)
        && !has.is_null()
        && c_api::read_local(entry, &mut id)
        && c_api::call_has(has, memory, id) != 0
}

/// The routine's answer without its changes: X4's checks in X4's order (valid, the place, an ancestor space,
/// already in the memory, else seen).
fn listed(entry: Address) -> u8 {
    let mut valid: u64 = 0;
    if entry.is_null() || !c_api::read_local(entry.offset(ENTRY_VALID), &mut valid) || valid == 0 {
        return 0;
    }
    if !place_allows(entry) {
        return 0;
    }
    if c_api::ancestor(entry) == 0 {
        return 0;
    }
    let player = player();
    if !player.is_null() && remembered(player, entry) {
        return 1;
    }
    u8::from(c_api::seen(entry) != 0)
}

/// X4's own routine inside the gate's pass, on its thread; the answer without changes everywhere else (C's
/// ofd_dispatch behind the stub's fixed address, ofd_entry).
pub fn dispatch(entry: Address) -> u8 {
    if c_api::depth() > 0 && os::thread_id() == c_api::pass_thread() {
        c_api::count_own();
        return c_api::original(entry);
    }
    c_api::count_asked();
    listed(entry)
}
