//! The image as this module believes it (C's tzl_pins): CreateTempZone's head, GetZoneAt, FindZoneAt, the stamp,
//! the find-or-create and the objective route's call window by their pins; the two entries' first bytes; the four
//! calls (GetZoneAt's create and find, FindZoneAt's stamp, the find-or-create's find); FindZoneAt's slot and load.
use x4::data::{export, mission_objective, sector, zone_registry};
use x4::facts::Function;
use x4::{Address, image};

use super::c_api;

/// The opcode of `call rel32`.
const CALL_OPCODE: u8 = 0xe8;

/// The call ending at `ret` (9.00 RVA) in the image at `base` calls `target` (C's `X4B(base, ret - 5)[0] == 0xe8 &&
/// X4REL(ret, rel) == target` with `rel` read before).
fn calls(base: Address, ret: u32, rel: i32, target: u32) -> bool {
    image::address_in(base, ret - 5).load_plain::<u8>() == CALL_OPCODE && image::rel(ret, rel) == target
}

/// The rel32 of the call ending at `ret` (C's memcpy of the 4 bytes before it).
fn rel_of(base: Address, ret: u32) -> i32 {
    image::address_in(base, ret - 4).load_plain::<i32>()
}

/// `pin` holds in the image at `base`.
fn pinned(base: Address, pin: &'static Function) -> bool {
    c_api::pin_holds_in(base, pin)
}

/// Every pin holds in the image at `base` (the image, or a C test's copy), in C's order.
pub fn pins_verify(base: Address) -> bool {
    let a = rel_of(base, export::proposed::GET_ZONE_AT_RETURN_CREATE);
    let b = rel_of(base, sector::proposed::FIND_ZONE_AT_RETURN_STAMP);
    let c = rel_of(base, export::proposed::GET_ZONE_AT_RETURN_FIND);
    let d = rel_of(base, sector::proposed::FIND_OR_CREATE_ZONE_AT_RETURN_FIND);
    let create = sector::site::CREATE_TEMP_ZONE_POST_NOW.rva;
    let stamp = zone_registry::function::TOUCH.rva;
    let find = sector::function::FIND_ZONE_AT.rva;
    pinned(base, &sector::proposed::pin::CREATE_TEMP_ZONE_POST_NOW_HEAD)
        && image::bytes_are_in(base, create, &c_api::create_head())
        && pinned(base, &export::proposed::pin::GET_ZONE_AT_WHOLE)
        && pinned(base, &sector::proposed::pin::FIND_ZONE_AT_WHOLE)
        && pinned(base, &zone_registry::proposed::pin::TOUCH_WHOLE)
        && image::bytes_are_in(base, stamp, &c_api::stamp_head())
        && calls(base, export::proposed::GET_ZONE_AT_RETURN_CREATE, a, create)
        && calls(base, sector::proposed::FIND_ZONE_AT_RETURN_STAMP, b, stamp)
        && calls(base, export::proposed::GET_ZONE_AT_RETURN_FIND, c, find)
        && calls(base, sector::proposed::FIND_OR_CREATE_ZONE_AT_RETURN_FIND, d, find)
        && image::bytes_are_in(base, sector::FIND_ZONE_AT_SLOT_LOAD, &c_api::find_slot())
        && image::bytes_are_in(base, sector::proposed::FIND_ZONE_AT_STAMP_LOAD, &c_api::find_stamp_load())
        && sector::proposed::FIND_ZONE_AT_STAMP_LOAD + 8 == sector::proposed::FIND_ZONE_AT_RETURN_STAMP
        && pinned(base, &sector::proposed::pin::FIND_OR_CREATE_ZONE_AT_WHOLE)
        && pinned(base, &mission_objective::proposed::pin::ROUTE_FIND_OR_CREATE_CALL_WINDOW)
}
