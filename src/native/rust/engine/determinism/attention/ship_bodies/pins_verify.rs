//! The pins the rule and the sites rely on (sbody_pins): slot 876 whole, GetTransformRelativeTo's first 0x40
//! bytes, the 250 km constant and the rotation rows template; then the function table from the image.
use x4::data::{component, pos_rot, ship};
use x4::facts::Function;
use x4::pin_ok;

use super::c_api::{self, Functions};
use super::state::STATE;

/// The four pins, in C's order.
static PINS: [&Function; 4] = [
    &ship::proposed::function::WANTS_BODIES,
    &component::function::TRANSFORM_RELATIVE_TO,
    &ship::proposed::pin::BODIES_RANGE_SQUARED,
    &pos_rot::proposed::pin::POSROT_IDENTITY_ROWS,
];

/// Every pin holds: the table is filled from the image. The first that does not sets pin_failed_rva; false.
pub fn pins_verify() -> bool {
    for pin in PINS {
        if !pin_ok(pin) {
            c_api::set_pin_failed_rva(pin.rva);
            return false;
        }
    }
    STATE.functions.set(Functions::from_image());
    true
}
