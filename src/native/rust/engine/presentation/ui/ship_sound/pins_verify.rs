//! The pins: X4's start is the pinned body, and each class's slot holds it (or our wrapper, once installed).
use x4::data::ship;
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::{SLOT_OFFSET, VTABLES};

/// 1 when the body and every slot hold (C: ss_pins).
pub fn pins() -> bool {
    if !c_api::body_pin_ok() {
        return false;
    }
    let start = ship::proposed::function::START_OWN_SOUNDS.entry().value();
    for (class, vtable) in VTABLES.iter().enumerate() {
        let Some(slot) = image::address(*vtable).offset(SLOT_OFFSET).read::<usize>() else {
            return false;
        };
        if slot != start && !(STATE.installed.get() != 0 && STATE.swapped.get()[class] != 0) {
            return false;
        }
    }
    true
}
