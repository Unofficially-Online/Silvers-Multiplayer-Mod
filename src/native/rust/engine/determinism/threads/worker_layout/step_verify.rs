//! path_release of every admitted step, after the apply: laid out, and the Jolt entry still ours (C: wlay_check).
use x4::CText;

use super::c_api;
use super::state::STATE;
use super::workers_arm::jolt_entry;

/// True to go on; false stops the gate (WLAY_STOP_REASON), the stage says why.
pub fn check() -> bool {
    if !STATE.armed.is_set() {
        return true;
    }
    if !STATE.applied.is_set() {
        if STATE.stage.get().is(c"armed") {
            STATE.stage.set(CText::of(c"not_laid_out"));
        }
        return false;
    }
    if STATE.jolt.is_set() && jolt_entry().load_plain::<usize>() != c_api::jolt_code().value() {
        STATE.stage.set(CText::of(c"slot_changed"));
        return false;
    }
    true
}
