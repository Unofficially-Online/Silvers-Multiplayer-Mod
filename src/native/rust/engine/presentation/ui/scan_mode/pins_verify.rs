//! The pins: X4's scan-mode key case, and for the deep scan its per-frame block, can-scan, abort, finish and the
//! block's two constants; each checked once per session.
use x4::data::constants;
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::{GRACE_SECONDS, PIN_FAILED, PIN_HOLDS, PIN_UNCHECKED, RATE};

/// The key's case in X4's handler is the pinned one (C: scm_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == PIN_UNCHECKED {
        STATE.pins_checked.set(if c_api::key_case_pinned() { PIN_HOLDS } else { PIN_FAILED });
    }
    STATE.pins_checked.get() == PIN_HOLDS
}

/// The deep scan's block, can-scan, abort and finish, and the block's grace and rate (C: scm_scan_pins).
pub fn scan_pins() -> bool {
    if STATE.scan_pins_checked.get() == PIN_UNCHECKED {
        let grace = GRACE_SECONDS;
        let rate = RATE as f32;
        let holds = c_api::scan_functions_pinned()
            && image::address(constants::global::CONSTANT_SCAN_GRACE_SECONDS.rva).read::<f64>()
                == Some(grace)
            && image::address(constants::global::CONSTANT_FLOAT_HALF.rva).read::<f32>() == Some(rate);
        STATE.scan_pins_checked.set(if holds { PIN_HOLDS } else { PIN_FAILED });
    }
    STATE.scan_pins_checked.get() == PIN_HOLDS
}
