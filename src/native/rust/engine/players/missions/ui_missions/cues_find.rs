//! An MD cue by its ID in X4's universe ID map: the cue itself, NULL when the ID names no cue.
use x4::{Address, data, image};

use super::c_api;

/// The MD cue with this ID in the universe ID map, NULL when the ID names no cue (uimis_cue).
pub fn cue(id: u64) -> Address {
    if id == 0 || c_api::has_find() == 0 {
        return Address::NULL;
    }
    let global = image::address_in(c_api::image_base(), data::universe_id::global::MAP.rva);
    let Some(map) = global.read::<Address>() else {
        return Address::NULL;
    };
    let cue = c_api::find(map, id);
    if cue.is_null() {
        return Address::NULL;
    }
    // An object under that ID that is no MD cue names no cue either.
    let vtable = cue.read::<usize>();
    if vtable == Some(image::address(data::cue::global::VTABLE.rva).value()) { cue } else { Address::NULL }
}
