//! The pins of the arm: the guidance route's bytes, its call of the route search, and its five callers.
use x4::Address;
use x4::data::{galaxy, guidance};

use super::types::ROUTE_CALLERS;

/// The opcode of `call rel32` (an x86 instruction byte).
const CALL_OPCODE: u8 = 0xe8;
/// The bytes of `call rel32`.
const CALL_BYTES: u32 = 5;

/// Whether the 9.00 RVA `site` holds an E8 that calls `target` (C's glocal_calls: plain reads of the image).
pub fn calls(site: u32, target: u32) -> bool {
    let at: Address = x4::image::address(site);
    // rel32 byte by byte: the field is unaligned, and an i32 load there panics in a debug build (C's memcpy).
    let rel = i32::from_le_bytes([1, 2, 3, 4].map(|byte| at.offset(byte).load_plain::<u8>()));
    at.load_plain::<u8>() == CALL_OPCODE && x4::image::rel(site + CALL_BYTES, rel) == target
}

/// Every pin of the arm holds (C's glocal_pins).
pub fn pins_verify() -> bool {
    let route = &guidance::proposed::function::ROUTE;
    if !x4::pin_ok(route)
        || !calls(guidance::proposed::ROUTE_SEARCH_CALL, galaxy::proposed::function::ROUTE_SEARCH.rva)
        || guidance::proposed::ROUTE_SEARCH_CALL + CALL_BYTES != guidance::proposed::ROUTE_RETURN
    {
        return false;
    }
    for caller in ROUTE_CALLERS {
        if !calls(caller, route.rva) {
            return false;
        }
    }
    true
}
