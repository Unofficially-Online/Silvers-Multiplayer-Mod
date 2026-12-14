//! The four pointers at the front of the shared camera page and the effect distance in its shadow.
use x4::Address;
use x4::data::{cutscene_manager, settings, universe};

use super::super::c_api;
use super::super::types::{EFFECT_DISTANCE, MANAGER, MANAGER2, SETTINGS_SHADOW, SHADOW, slot};

/// The settings shadow follows the same layout as the real settings.
pub fn distance_field(base: Address) -> Address {
    base.offset(settings::proposed::EFFECT_DISTANCE)
}

/// Both manager slots start out as references to the same manager global.
pub fn target(i: u32) -> u32 {
    match c_api::site_slot(i) {
        slot::UNIVERSE => universe::global::INSTANCE.rva,
        slot::SETTINGS => settings::global::INSTANCE.rva,
        _ => cutscene_manager::global::INSTANCE.rva,
    }
}

/// The pointer slot read by the load after installation.
pub fn slot(i: u32) -> Address {
    c_api::page().offset(size_of::<usize>() * c_api::site_slot(i) as usize)
}

/// Slots in the order used by the load table.
fn pointers() -> [usize; 4] {
    [MANAGER, SHADOW, MANAGER2, SETTINGS_SHADOW].map(|at| c_api::page().offset(at).value())
}

/// Publish the four stand-ins and their fixed effect distance on the first arm.
pub fn page_slots() {
    c_api::page().store_plain(pointers());
    distance_field(c_api::page().offset(SETTINGS_SHADOW)).store_plain(EFFECT_DISTANCE);
}

/// Read the whole pointer block and distance before checking any slot.
pub fn page_slots_ok() -> i32 {
    let slots = c_api::page().load_plain::<[usize; 4]>();
    let distance = distance_field(c_api::page().offset(SETTINGS_SHADOW)).load_plain::<f32>();
    i32::from(slots == pointers() && distance == EFFECT_DISTANCE)
}
