//! The pins, once per session: X4's value thunk and value, a bone's transform and frame, the weapon's frame and
//! muzzle (the C table in types.h), the IKValue's place in a joint and X4's value slot as studied.
use x4::data::{ik_joint, ik_value};
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::PINS;

/// Every pin holds (paimp_pins): checked once (all rows, no early stop); later calls answer the first result.
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        STATE.pins_checked.set(1);
        for i in 0..PINS {
            if !c_api::pin_holds(i) {
                STATE.pins_checked.set(-1);
            }
        }
        let offset = image::address(ik_value::global::VBTABLE_OFFSET.rva).read::<i32>();
        if offset.is_none_or(|offset| offset != ik_joint::proposed::VALUE_BASE as i32) {
            STATE.pins_checked.set(-1);
        }
        let entry = value_slot().read::<usize>();
        if entry.is_none_or(|entry| entry != image::address(ik_value::proposed::rva::GET_THUNK).value()) {
            STATE.pins_checked.set(-1);
        }
    }
    STATE.pins_checked.get() > 0
}

/// X4's IKValue value slot in the image pilot_native reads (C's `X4B(pnat_base, PAIMP_VALUE_VTABLE) + slot`).
pub fn value_slot() -> x4::Address {
    image::address_in(c_api::pnat_base(), ik_value::global::VTABLE.rva)
        .offset(ik_value::proposed::slot::VALUE.offset())
}
