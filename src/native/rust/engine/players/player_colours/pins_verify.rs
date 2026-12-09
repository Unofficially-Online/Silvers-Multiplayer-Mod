//! The pins: the three entries' first instructions and pinned bytes, and getElapsedTime's registration under its
//! name, in the image at pilot_native's base (or a C test's stand-in).
use x4::data::{anark, ffi, universe_map_behavior as map};
use x4::{Address, image};

use super::c_api;
use super::types::{BLOCK_BYTES, ELAPSED_HEAD, ICON_HEAD, RELATION_HEAD};

/// The relation answer's entry (GetRelationStatus4).
pub const RELATION_ENTRY: u32 = ffi::proposed::site::GET_RELATION_STATUS4.rva;
/// getElapsedTime's entry.
pub const ELAPSED_ENTRY: u32 = anark::proposed::site::GET_ELAPSED_TIME.rva;
/// The icon colour's entry.
pub const ICON_ENTRY: u32 = map::proposed::function::ICON_COLOUR.rva;
/// The length of a `lea reg,[rip+rel32]`: the rel32 sits 3 bytes in.
const LEA_BYTES: u32 = 7;
/// Where the lea's rel32 sits.
const LEA_DISPLACEMENT: u32 = 3;

/// Whether the 5 bytes from `rva` sit in one 16-byte block (one compare-and-swap writes them).
fn in_one_block(rva: u32) -> bool {
    (rva.wrapping_add(4) & !(BLOCK_BYTES - 1)) == (rva & !(BLOCK_BYTES - 1))
}

/// The rel32 of the lea at `rva` in the image at `base`.
fn lea_displacement(base: Address, rva: u32) -> i32 {
    i32::from_le_bytes(image::bytes_in::<4>(base, rva + LEA_DISPLACEMENT))
}

/// Whether the bytes at `at` are `text` and its NUL (C's memcmp of the name; plain byte loads).
fn holds_text(at: Address, text: &core::ffi::CStr) -> bool {
    text.to_bytes_with_nul().iter().enumerate().all(|(i, byte)| at.offset(i).load_plain::<u8>() == *byte)
}

/// Whether the entries and their pinned bytes are X4's, getElapsedTime is registered under its name and every
/// entry's jump fits one block (pcol_pins).
pub fn pins() -> bool {
    let base = c_api::image_base();
    if base.is_null() {
        return false;
    }
    if !image::bytes_are_in(base, RELATION_ENTRY, &c_api::relation_head::<RELATION_HEAD>())
        || !c_api::pin_holds_in(base, &ffi::proposed::pin::GET_RELATION_STATUS4_START)
    {
        return false;
    }
    if !image::bytes_are_in(base, ELAPSED_ENTRY, &c_api::elapsed_head::<ELAPSED_HEAD>())
        || !c_api::pin_holds_in(base, &anark::proposed::pin::GET_ELAPSED_TIME_START)
    {
        return false;
    }
    if !image::bytes_are_in(base, ICON_ENTRY, &c_api::icon_head::<ICON_HEAD>())
        || !c_api::pin_holds_in(base, &map::proposed::pin::ICON_COLOUR_RELATION_COLOURS)
    {
        return false;
    }
    let registration = anark::proposed::GET_ELAPSED_TIME_REGISTRATION;
    let name_registration = anark::proposed::GET_ELAPSED_TIME_NAME_REGISTRATION;
    if !image::bytes_are_in(base, registration, &c_api::LEA_RDX)
        || !image::bytes_are_in(base, name_registration, &c_api::LEA_R8)
    {
        return false;
    }
    let rel = lea_displacement(base, registration);
    if image::rel(registration + LEA_BYTES, rel) != ELAPSED_ENTRY {
        return false;
    }
    let rel = lea_displacement(base, name_registration);
    // C adds the rel32 as an unsigned 32-bit number to the lea's end in the image (X4B(...) + 7 + (uint32_t)rel).
    let name = image::address_in(base, name_registration).offset(LEA_BYTES as usize + rel as u32 as usize);
    if !holds_text(name, c"getElapsedTime") {
        return false;
    }
    in_one_block(RELATION_ENTRY) && in_one_block(ELAPSED_ENTRY) && in_one_block(ICON_ENTRY)
}
