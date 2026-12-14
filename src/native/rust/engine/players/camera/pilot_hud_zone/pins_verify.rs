//! The pins: X4's scanner, rescan, player setter and event code as studied, and the four scanner vtables' slots.
use x4::data::{
    adjacent_zone_scanner as scanner, basic_message_source, changed_highway_section_event, event_listener,
    fast_object_source, message_manager, player_cap_ship_source, ui_message_manager,
};
use x4::facts::{Function, Global, Slot};
use x4::{c::is, image};

use super::c_api;
use super::state::STATE;
use super::types::{PINS, VTABLES};

/// The pinned functions in C's order (phz_pin_table).
static PIN_TABLE: [&Function; PINS] = [
    &scanner::proposed::function::SET_PLAYER,
    &scanner::proposed::function::RESCAN,
    &scanner::proposed::function::START,
    &message_manager::proposed::function::UI_MESSAGE_MANAGER_SET_PLAYER,
    &scanner::proposed::pin::ON_CHANGED_ZONE,
    &changed_highway_section_event::proposed::pin::DISPATCH,
];

/// AdjacentZoneScanner, BasicMessageSource, FastObjectSource, PlayerCapShipSource in C's order (phz_vtables).
static SCANNER_VTABLES: [&Global; VTABLES] = [
    &scanner::global::VTABLE,
    &basic_message_source::global::VTABLE,
    &fast_object_source::global::VTABLE,
    &player_cap_ship_source::global::VTABLE,
];

/// Whether the image's `vtable` holds `function` in `slot` (C's `vtable[slot] != X4P(rva)`, a plain load).
fn slot_holds(vtable: &Global, slot: Slot, function: &Function) -> bool {
    let entry = image::address(vtable.rva).offset(slot.offset()).load_plain::<usize>();
    entry == image::address(function.rva).value()
}

/// Every pin and vtable slot as studied; then the places and (first time) the event handlers' C state are set.
/// A miss names its RVA in pin_failed_rva (phz_pins, at the arming of gate.pilot_present_hud_zone).
pub fn pins() -> bool {
    for function in PIN_TABLE {
        if !x4::pin_ok(function) {
            c_api::set_pin_failed_rva(function.rva);
            return false;
        }
    }
    let set_player = &scanner::proposed::function::SET_PLAYER;
    let handler = &scanner::proposed::pin::ON_CHANGED_ZONE;
    for vtable in SCANNER_VTABLES {
        if !slot_holds(vtable, scanner::slot::SET_PLAYER, set_player) {
            c_api::set_pin_failed_rva(vtable.rva);
            return false;
        }
        if !is(c_api::events_installed())
            && (!slot_holds(vtable, event_listener::slot::CHANGED_ZONE, handler)
                || !slot_holds(vtable, event_listener::slot::CHANGED_HIGHWAY_SECTION, handler))
        {
            c_api::set_pin_failed_rva(vtable.rva);
            return false;
        }
    }
    c_api::set_manager_at(image::address(ui_message_manager::global::INSTANCE.rva));
    STATE.scan.set(image::address(set_player.rva));
    if !is(c_api::events_installed()) {
        for (i, vtable) in SCANNER_VTABLES.iter().enumerate() {
            c_api::set_event_vtable(i as u32, image::address(vtable.rva));
        }
        c_api::set_event_originals(image::address(handler.rva));
        c_api::set_rng_word_source();
    }
    true
}
