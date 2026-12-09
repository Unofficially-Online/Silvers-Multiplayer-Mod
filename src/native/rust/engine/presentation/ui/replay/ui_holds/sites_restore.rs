//! The stop: the wrapper off, X4's two calls put back; the sites stay ours when they cannot be (the wrapper then
//! passes everything through).
use x4::Ordering;
use x4::data::universe;

use super::c_api;
use super::state::STATE;

/// Off, and both sites X4's again when they can be (uih_restore).
pub fn restore() {
    STATE.on.swap(0, Ordering::SeqCst);
    if STATE.installed.get() == 0 {
        return;
    }
    let add = &universe::proposed::site::UI_HOLD_ADD_KEEP_CALL_SITE;
    let drop = &universe::proposed::site::UI_HOLD_DROP_KEEP_CALL_SITE;
    if c_api::site_uninstall(add.rva, add.target, 0) && c_api::site_uninstall(drop.rva, drop.target, 1) {
        STATE.installed.set(0);
    }
}
