//! The pins: X4's "own property" test with its first instruction, the map colour with its two calls, and the three
//! UI exports that call the test, in the image at pilot_native's base (or a C test's stand-in).
use x4::data::{component, ui_exports, universe_map_behavior as map};
use x4::{Address, image};

use super::c_api;
use super::types::{BLOCK_BYTES, MAP_SITES, PATCH_BYTES, REL_CALLERS};

/// The map colour's two calls of X4's player-property test, in C's order (esc_map_sites).
pub const MAP_CALLS: [u32; MAP_SITES] = [
    map::proposed::site::ICON_COLOUR_OWNED_CALL_SITE_1.rva,
    map::proposed::site::ICON_COLOUR_OWNED_CALL_SITE_2.rva,
];

/// The UI exports' calls of the "own property" test, in C's order (esc_rel_callers).
const REL_CALLS: [u32; REL_CALLERS] = [
    ui_exports::proposed::GET_RELATION_STATUS_OWN_PROPERTY_CALL_SITE,
    ui_exports::proposed::GET_RELATION_STATUS3_OWN_PROPERTY_CALL_SITE,
    ui_exports::proposed::GET_RELATION_STATUS4_OWN_PROPERTY_CALL_SITE,
];

/// Whether the 5 bytes from `rva` and `rva + 4` sit in one 16-byte block (one compare-and-swap writes them).
fn in_one_block(rva: u32) -> bool {
    (rva.wrapping_add(4) & !(BLOCK_BYTES - 1)) == (rva & !(BLOCK_BYTES - 1))
}

/// Whether the image at `base` holds a `call rel32` at `site` that reaches `callee` (C's byte test, then X4REL).
fn calls(base: Address, site: u32, callee: u32) -> bool {
    let bytes = image::bytes_in::<PATCH_BYTES>(base, site);
    let rel = i32::from_le_bytes([bytes[1], bytes[2], bytes[3], bytes[4]]);
    bytes[0] == c_api::CALL_OPCODE && image::rel(site.wrapping_add(PATCH_BYTES as u32), rel) == callee
}

/// True when X4's code is the pinned one (esc_pins).
pub fn pins() -> bool {
    let base = c_api::image_base();
    let test = component::proposed::function::IS_OWN_PROPERTY_FOR_UI.rva;
    if base.is_null()
        || !c_api::pin_holds_in(base, &component::proposed::pin::IS_OWN_PROPERTY_FOR_UI_WHOLE)
        || !image::bytes_are_in(base, test, &c_api::rel_entry_bytes())
    {
        return false;
    }
    if !c_api::pin_holds_in(base, &map::proposed::pin::ICON_COLOUR_WHOLE) {
        return false;
    }
    let player_property = component::proposed::function::IS_PLAYER_PROPERTY.rva;
    for site in MAP_CALLS {
        if !calls(base, site, player_property) || !in_one_block(site) {
            return false;
        }
    }
    for site in REL_CALLS {
        if !calls(base, site, test) {
            return false;
        }
    }
    in_one_block(test)
}
