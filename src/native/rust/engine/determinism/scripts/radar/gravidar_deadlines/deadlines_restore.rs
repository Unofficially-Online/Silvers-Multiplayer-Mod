//! The stop: open scopes still restore their own words; this gives the slot back (C: gdl_restore).
use x4::Ordering;

use super::c_api;
use super::state::STATE;

/// Give U::Sector's Move slot back to X4.
pub fn restore() {
    if !STATE.armed.is_set() {
        return;
    }
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.is_set() && c_api::slot_to_x4() != 0 {
        STATE.installed.set(false);
    }
    STATE.restored.set(!STATE.installed.is_set());
}
