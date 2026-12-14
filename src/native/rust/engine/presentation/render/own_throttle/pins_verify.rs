//! The pins: the twelve pieces of X4's code whose meaning the model copies (GetPlayerSpeed, vfunc13, the ramp,
//! vfunc33's smoothing, the handlers, the key step, the actual speed fraction, the forward speed), checked once.
use super::c_api::{self, PINS};
use super::state::STATE;

/// True when every pinned piece is X4's; checked once, the answer kept (othr_pins).
pub fn pins() -> bool {
    if STATE.arming.pins_checked.get() == 0 {
        let ok = (0..PINS).all(c_api::pin_holds);
        STATE.arming.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.arming.pins_checked.get() == 1
}
