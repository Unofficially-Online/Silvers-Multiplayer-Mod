//! The X4 code pilot death relies on, checked once at the arming (C's pdeath_pins: every function of the pin
//! table, X4's player-killed slot, the suit's movement setter, the eject's ware filter), the failure that
//! stops the session (stop 163) and the event text gate.pilot_death_frame answers. The pin table is C's
//! (pilot_death/c_kept_pins_cause.h); the two vtable slots are the generated facts'.
use x4::data::{component, player, ship_small, space_suit, ware_filter_by_equipment};
use x4::facts::{Function, Global, Slot};
use x4::mem::{hash_ok_c, image_slice};
use x4::{Address, CText, Row, image};

use super::x4_needs::{PINS, Pin};
use super::{c_api, suit_state};

/// A pinned range holds: it hashes as pinned.
fn pin_holds(pin: &Pin) -> bool {
    hash_ok_c(image_slice(image::p(pin.0), pin.1 as usize), pin.2.as_ptr())
}

/// `slot` of `vtable` in the running image holds `function`'s entry.
fn slot_holds(vtable: Global, slot: Slot, function: &Function) -> bool {
    let entry = image::address(vtable.rva).offset(slot.offset());
    entry.load_plain::<Address>() == image::address(function.rva)
}

/// Every check in C's order; the first failure's RVA, None when all hold.
fn first_failure() -> Option<u32> {
    if let Some(pin) = PINS.iter().find(|pin| !pin_holds(pin)) {
        return Some(pin.0);
    }
    if !slot_holds(player::global::VTABLE, player::slot::KILLED_VSLOT, &player::proposed::function::KILLED) {
        return Some(player::global::VTABLE.rva);
    }
    let suit = space_suit::global::SPACESUIT_VTABLE;
    let setter = component::proposed::slot::SET_MOVEMENT_CONTROLLER;
    if !slot_holds(suit, setter, &ship_small::proposed::function::SET_CONTROLLER) {
        return Some(suit.rva);
    }
    if !suit_state::filter_ok() {
        return Some(ware_filter_by_equipment::global::VTABLE.rva);
    }
    None
}

/// The pins hold (C's pdeath_pins): checked once, the answer kept (pdeath_pins_checked 1 / -1).
pub fn pins() -> bool {
    if c_api::pins_checked() == 0 {
        let failure = first_failure();
        if let Some(rva) = failure {
            c_api::set_pin_failed_rva(rva);
        }
        c_api::pins_checked_set(if failure.is_none() { 1 } else { -1 });
    }
    c_api::pins_checked() == 1
}

/// The module failed (C's pdeath_fail): the first failure's why stays; always false, as C's 0.
pub fn fail(why: CText) -> bool {
    c_api::stage_set(CText::of(c"failed"));
    if c_api::why().is(c"-") {
        c_api::why_set(why);
    }
    c_api::failed_set(1);
    false
}

/// One event for gate.pilot_death_frame, "kind:slot" after a comma (C's pdeath_event): kept when it fits.
pub fn event(kind: CText, k: u32) {
    let room = c_api::events_room();
    let mut row = Row::begin_c(c_api::events_end(), room);
    row.append_text(if c_api::event_length() != 0 { "," } else { "" }).append_ctext(kind);
    row.append_text(":").append_uint(k);
    let written = row.len();
    if written > 0 && written < room {
        c_api::event_length_add(written);
    }
}
