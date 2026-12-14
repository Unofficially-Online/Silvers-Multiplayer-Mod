//! The pins: X4's tint action and its colour-blind transform, still as studied.
use x4::CText;

use super::c_api;
use super::state::STATE;
use x4::data;

/// Whether X4's tint action and colour transform are the pinned ones; checked once, a miss noted as "pins".
pub fn pins() -> bool {
    if !STATE.pins_checked.is_set() {
        STATE.pins_checked.set(true);
        let ok = c_api::image_mapped()
            && x4::pin_ok(&data::set_cockpit_tint_action::function::EXECUTE)
            && x4::pin_ok(&data::colour_map::proposed::pin::APPLY_COLOUR_BLIND_WHOLE);
        STATE.pins_ok.set(ok);
        if !ok {
            STATE.why.set(CText::of(c"pins"));
        }
    }
    STATE.pins_ok.is_set()
}
