//! Hold the effect distance at the fixed value between arming and installing the effects group.
use x4::Address;
use x4::data::settings;

use super::super::c_api;
use super::super::state::PARTS;
use super::super::types::EFFECT_DISTANCE;
use super::page_slots::distance_field;

/// Only writers require the alignment needed by the interlocked operations.
fn field(writing: bool) -> Option<Address> {
    let settings = x4::image::address(settings::global::INSTANCE.rva).read::<usize>()?;
    if settings == 0 || (writing && settings & 3 != 0) {
        return None;
    }
    Some(distance_field(Address::new(settings)))
}

/// Reject non-finite settings even if all four bytes were readable.
fn distance(field: Address) -> Option<f32> {
    field.read::<f32>().filter(|v| v.is_finite())
}

/// Return the current value for status, with the usual sentinel for an unreadable setting.
pub fn own_distance() -> f32 {
    field(false).and_then(distance).unwrap_or(-1.0)
}

/// Save the first value before the exchange, including across a loading UI reload.
pub fn effect_hold() -> i32 {
    if PARTS.effect_held.get() != 0 {
        return 1;
    }
    let Some(at) = field(true) else {
        return 0;
    };
    let Some(own) = distance(at) else {
        return 0;
    };
    PARTS.effect_own.set(own);
    c_api::exchange_effect(at, EFFECT_DISTANCE.to_bits() as i32);
    PARTS.effect_held.set(1);
    1
}

/// Restore the saved bits only while the menu has left our value alone, then always drop the hold.
pub fn give_back_effects() {
    if PARTS.effect_held.get() == 0 {
        return;
    }
    if let Some(at) = field(true) {
        at.compare_exchange_i32(EFFECT_DISTANCE.to_bits() as i32, PARTS.effect_own.get().to_bits() as i32);
    }
    PARTS.effect_held.set(0);
}
