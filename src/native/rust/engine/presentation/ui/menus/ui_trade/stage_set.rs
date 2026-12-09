//! The family's switch (the trade family of native_gate_ui_replay) and its stage with the first failure's reason.
use core::ffi::CStr;

use x4::CText;

use super::c_api;
use super::state::STATE;
use super::types::FAMILY_TRADE;

/// The trade family is on in this session (uitrade_wanted).
pub fn wanted() -> bool {
    c_api::replay_armed() != 0 && c_api::families() & FAMILY_TRADE != 0
}

/// The stage says failed; the first failure's reason stays. Answers false (uitrade_fail's 0).
pub fn fail(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(c"failed"));
    if STATE.why.get().is(c"-") {
        STATE.why.set(CText::of(why));
    }
    false
}
