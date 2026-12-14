//! The picks' pins: each cast call with the bytes before it as studied.
use super::c_api;
use super::figure_arm::refuse;
use super::types::PICKS;

/// Every pick's span as pinned; a refusal names the cast call (ffig_pick_pinned).
pub fn picks_pinned() -> bool {
    for pick in &PICKS {
        if !c_api::pin_holds(pick.span) {
            return refuse(c"pick_pin", pick.cast.rva);
        }
    }
    true
}
