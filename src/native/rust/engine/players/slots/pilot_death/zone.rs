//! A controller outside its scope borrows its own environment zone for one frame refresh.
use core::ffi::c_void;

use x4::c::Opaque;
use x4::data::universe;
use x4::{Address, image};

use super::c_api;
use super::entry_sites::ZONE;

/// Walk the bank in exchange order. A stored null is distinct from an absent region.
fn stored(k: u32) -> Option<Address> {
    let mut offset = 0u32;
    for i in 0..c_api::zone_regions() {
        if c_api::zone_saved(i) == 0 {
            continue;
        }
        if c_api::zone_offset(i) == universe::global::PLAYER_CONTROLLER_ENVIRONMENT_ZONE.rva
            && c_api::zone_size(i) == 8
            && offset.wrapping_add(8) <= c_api::zone_length(k)
        {
            return Some(c_api::zone_store(k).offset(offset as usize).load_plain());
        }
        offset = offset.wrapping_add(c_api::zone_size(i));
    }
    None
}

/// Leave the output alone when the region is missing or truncated.
pub fn stored_into(k: u32, out: *mut *mut c_void) -> bool {
    let Some(zone) = stored(k) else {
        return false;
    };
    Address::new(out as usize).store_plain(zone);
    true
}

/// Keep the live pointer volatile and restore it immediately after X4 returns.
pub fn refresh(controller: Opaque) {
    let target = ZONE.target(c_api::zone_original());
    let rva = universe::global::PLAYER_CONTROLLER_ENVIRONMENT_ZONE.rva;
    let live = image::address_in(c_api::native_base(), rva);
    let slot = c_api::zone_slot(controller);
    if slot != 0
        && c_api::scope_slot() != slot
        && c_api::zone_frame() != 0
        && let Some(zone) = stored(slot)
    {
        if zone.is_null() {
            c_api::zone_none_add();
            return;
        }
        let saved = c_api::zone_live(live);
        c_api::zone_live_set(live, zone);
        let original: extern "C" fn(Opaque) = target.as_c_fn().expect("zone refresh");
        original(controller);
        c_api::zone_live_set(live, saved);
        c_api::zone_own_add();
        return;
    }
    if c_api::zone_live(live).is_null() {
        c_api::zone_none_add();
        return;
    }
    let original: extern "C" fn(Opaque) = target.as_c_fn().expect("zone refresh");
    original(controller);
}
