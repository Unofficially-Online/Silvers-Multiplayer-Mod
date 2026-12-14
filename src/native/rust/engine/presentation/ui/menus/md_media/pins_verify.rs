//! The pins: X4's functions, the action's vtable slot and the UI's four entries are the ones this module was
//! written for; checked once.
use super::c_api;
use super::state::STATE;
use super::types::UI_ENTRIES;

/// 1 when every pin holds, checked once per session (C: mdv_pins); C's order, the first failure ends.
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = c_api::PINS.iter().all(|pin| pin());
        for entry in 0..UI_ENTRIES {
            if !ok {
                break;
            }
            ok = c_api::ui_pin(entry);
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
