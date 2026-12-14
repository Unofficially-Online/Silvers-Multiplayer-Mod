//! What the C unit sees of body mass while C code still reads it (the tests, the status dump list): the
//! census functions under their C names with the caller's reader, and what the Lua row asks of C (the
//! registry's slots, the gate's checked reader sample_read).
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::Address;
use x4::Row;
use x4::c::{flag, put, refer};

use super::census_count::{census, census_text, is_fallback, manager};
use super::lua_export;
use super::types::{Census, FALLBACK_WORDS, ReadFn};

/// The component in actor slot `slot` (0-based), NULL when empty (registry's actor_components).
pub fn actor_component(slot: u32) -> Address {
    actor_component_c(slot)
}

/// The runtime ID actor slot `slot` (0-based) was filled with (registry's actor_ids).
pub fn actor_id(slot: u32) -> u64 {
    actor_id_c(slot)
}

/// Actor `actor` (1-based) is a fixture ship (registry).
pub fn actor_is_ship(actor: u32) -> bool {
    actor_is_ship_c(actor) != 0
}

/// The gate's checked reader's address (C's sample_read).
pub fn sample_read_address() -> usize {
    sample_read_c()
}

/// The caller's reader by its C pointer.
fn reader(read: Option<ReadFn>) -> ReadFn {
    read.expect("body_mass reader")
}

/// C's body_mass_census: the record written, 1 when counted.
fn census_c(read: Option<ReadFn>, manager: Address, out: *mut Census) -> c_int {
    let mut c = Census::default();
    let counted = census(reader(read), manager, &mut c);
    put(out, c);
    flag(counted)
}

/// C's body_mass_census_text.
fn census_text_c(c: *const Census, out: *mut c_char, capacity: usize) -> c_int {
    let mut row = Row::begin_c(out, capacity);
    census_text(&refer(c).copied().unwrap_or_default(), &mut row)
}

x4::c_api! {
    module "determinism/physics/body_mass" prefix x4bmass;
    functions {
        fn body_mass_is_fallback(words: *const u32, inv_mass_bits: u32) -> c_int = flag(is_fallback(
            refer(words.cast::<[u32; FALLBACK_WORDS]>()).expect("body_mass words"), inv_mass_bits));
        fn body_mass_manager(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>,
            object: *const c_void, record: *const u8, iface_offset: c_uint) -> Address =
            manager(reader(read), Address::new(object as usize), Address::new(record as usize), iface_offset)
                .unwrap_or(Address::NULL);
        fn body_mass_census(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>,
            manager: *const u8, c: *mut Census) -> c_int = census_c(read, Address::new(manager as usize), c);
        fn body_mass_census_text(c: *const Census, out: *mut c_char, capacity: usize) -> c_int =
            census_text_c(c, out, capacity);
    }
    lua {
        lua_body1_mass_census = lua_export::body1_mass_census;
    }
    imports {
        fn actor_component_c(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id_c(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn actor_is_ship_c(actor: c_uint) -> c_int = "actor_is_ship(actor)";
        fn sample_read_c() -> usize = "(uintptr_t)sample_read";
    }
    layouts {
        type body_mass_census_t = Census {
            bodies: bodies, dynamic: dynamic, seen: seen, fallback: fallback, differ: differ,
            updated: updated, unreadable: unreadable,
        };
    }
}
