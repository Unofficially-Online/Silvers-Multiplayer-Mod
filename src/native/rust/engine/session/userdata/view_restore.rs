//! At the stop: X4's export entries back; the documents are not refilled (udv_restore).
use x4::CText;

use super::c_api;
use super::state::STATE;

/// X4's three export entries back when ours are in (udv_restore).
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    c_api::unpatch();
    STATE.armed.set(0);
    STATE.why.set(CText::of(c"restored"));
}
