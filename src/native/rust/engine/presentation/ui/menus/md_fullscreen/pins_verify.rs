//! The pins: every X4 function this module patches or calls is the one it was written for; checked once.
use super::c_api;
use super::state::STATE;

/// 1 when every pin holds, checked once per session (C: mfs_pins); the pins in C's order, the first failure ends.
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let ok = c_api::PINS.iter().all(|pin| pin());
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
