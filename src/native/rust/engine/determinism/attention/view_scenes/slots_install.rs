//! Slot 943 of Zone and Highway swapped to our answers: data compare-and-swap of the two vtable entries, install,
//! the ownership check and the removal (C's view_scenes/install.h).
use x4::data::{highway, zone};
use x4::{Address, image, patch};

use super::c_api;
use super::state::STATE;

/// Bytes of one vtable entry.
const ENTRY_BYTES: usize = core::mem::size_of::<u64>();

/// Zone's vtable entry of slot 943.
fn zone_slot() -> Address {
    image::address(zone::proposed::site::GET_PHYSICS_SCENE_SLOT_SITE.rva)
}

/// Highway's vtable entry of slot 943.
fn highway_slot() -> Address {
    image::address(highway::proposed::site::GET_PHYSICS_SCENE_SLOT_SITE.rva)
}

/// X4's own Zone answer, as the entry holds it.
fn zone_native() -> u64 {
    image::address(zone::proposed::function::GET_PHYSICS_SCENE.rva).value() as u64
}

/// X4's own Highway answer.
fn highway_native() -> u64 {
    image::address(highway::proposed::function::GET_PHYSICS_SCENE.rva).value() as u64
}

/// One vtable entry from `expected` to `value`: made writable, swapped, protection back (C's vsc_swap).
fn slot_swap(slot: Address, expected: u64, value: u64) -> bool {
    let Some(old) = patch::protect_code(slot, ENTRY_BYTES, patch::PAGE_READWRITE) else { return false };
    let actual = slot.compare_exchange_u64(expected, value);
    let _ = patch::protect_code(slot, ENTRY_BYTES, old);
    actual == expected
}

/// Both entries hold X4's own answers (C's vsc_slots_native).
pub fn slots_native() -> bool {
    zone_slot().load_plain::<u64>() == zone_native() && highway_slot().load_plain::<u64>() == highway_native()
}

/// Both entries to our answers, Zone's back when Highway's fails (C's vsc_install).
pub fn slots_install() -> bool {
    let (ours_zone, ours_highway) = c_api::answer_codes();
    if !slot_swap(zone_slot(), zone_native(), ours_zone) {
        return false;
    }
    if !slot_swap(highway_slot(), highway_native(), ours_highway) {
        slot_swap(zone_slot(), ours_zone, zone_native());
        return false;
    }
    STATE.installed.set(true);
    true
}

/// Not installed, or both entries still ours (C's vsc_owned).
pub fn slots_owned() -> bool {
    let (ours_zone, ours_highway) = c_api::answer_codes();
    !STATE.installed.is_set()
        || (zone_slot().load_plain::<u64>() == ours_zone
            && highway_slot().load_plain::<u64>() == ours_highway)
}

/// Both entries back to X4's; installed cleared only when both went back (C's vsc_remove).
pub fn slots_restore() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    let (ours_zone, ours_highway) = c_api::answer_codes();
    let zone_back = slot_swap(zone_slot(), ours_zone, zone_native());
    let highway_back = slot_swap(highway_slot(), ours_highway, highway_native());
    if zone_back && highway_back {
        STATE.installed.set(false);
    }
    zone_back && highway_back
}
