//! Whether X4's code is the code the module was written for: the can test's and the send's heads, the
//! charge's start, the per-frame power, and X4's full-power seconds equal to ours (checked once).
use x4::data::constants;
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::FULL_SECONDS;

/// The pins hold (the answer kept after the first check) (C: scl_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let holds = c_api::code_pinned()
            && image::read_global::<f64>(&constants::global::CONSTANT_LRS_FULL_SECONDS) == Some(FULL_SECONDS);
        STATE.pins_checked.set(if holds { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
