//! The pins of X4's code the stand-ins rely on, checked once (C's vcam_pins).
use x4::data::{camera, cutscene_shot, lib, overlay_camera, shot_camera, stub};
use x4::{image, mem, require};

use super::state::STATE;

/// The pins hold (checked at the first call, the answer kept: C's vcam_pins_checked 1 / -1).
pub fn pins_check() -> bool {
    if STATE.pins_checked.get() == 0 {
        let ok = require::pin_ok(&camera::proposed::pin::GET_OFFSET_3BE)
            && require::pin_ok(&shot_camera::proposed::function::RELEASE)
            && require::pin_ok(&shot_camera::proposed::function::UPDATE)
            && require::pin_ok(&cutscene_shot::proposed::pin::TARGET)
            && require::pin_ok(&lib::proposed::pin::RETURN_TRUE)
            && slot_one_returns_true();
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}

/// The cutscene camera's vtable slot 1 is X4's "return true" (C's read_local of the slot, then the compare).
fn slot_one_returns_true() -> bool {
    let slot = image::p(overlay_camera::global::VTABLE.rva).wrapping_add(8);
    mem::read::<usize>(slot) == Some(image::p(stub::rva::RETURN_TRUE) as usize)
}
