//! The stop: the worker's entry back by CAS (the page stays: a call inside the trampoline finishes there); the
//! status's intact check.
use x4::CText;

use super::c_api;
use super::state::STATE;

/// X4's entry bytes back; why= "off", or "restore" when the entry is not ours any more (C: ifb_restore).
pub fn restore() {
    if STATE.installed.get() != 0 && c_api::entry_restore() {
        STATE.installed.set(0);
        STATE.why.set(CText::of(c"off"));
    } else if STATE.installed.get() != 0 {
        STATE.why.set(CText::of(c"restore"));
    }
}

/// Not installed, or the entry still jumps to our stub (C: ifb_intact).
pub fn intact() -> bool {
    STATE.installed.get() == 0 || c_api::entry_holds_jump()
}
