//! The session's end: X4's own way again (kept C restores the sites and the slot); what runs is the UI's from here.
use x4::{Address, CText};

use super::c_api;
use super::state::STATE;

/// Restores X4's code and empties the table (C: mdv_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    if !c_api::uninstall() {
        STATE.why.set(CText::of(c"restore"));
    }
    for picture in &STATE.pictures {
        picture.clear();
    }
    STATE.made.set(Address::NULL);
    STATE.armed.set(0);
}
