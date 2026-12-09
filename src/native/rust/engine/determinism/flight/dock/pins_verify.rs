//! The check that the controller layout read here is still the X4 code it was taken from.
use x4::data::{dock_movement_controller as dock, undock_movement_controller as undock};
use x4::pin_ok;

use super::state::STATE;

/// True when X4's dock get_transform, dock constructor and undock get_transform still hold the studied bytes
/// (checked once, in C's order).
pub fn pins_verify() -> bool {
    if !STATE.pins_verified.is_set() {
        if !pin_ok(&dock::proposed::pin::GET_TRANSFORM_WHOLE)
            || !pin_ok(&dock::function::CONSTRUCT)
            || !pin_ok(&undock::proposed::pin::GET_TRANSFORM_WHOLE)
        {
            return false;
        }
        STATE.pins_verified.set(true);
    }
    true
}
