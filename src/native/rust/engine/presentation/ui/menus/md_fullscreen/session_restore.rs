//! The session's end: X4's own way again (the sites back by kept C, a held RNG word back, the table emptied).
use x4::CText;

use super::c_api;
use super::presentation_filter::leave_done;
use super::state::STATE;

/// Restores X4's code and empties the table (C: mfs_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    if !c_api::uninstall() {
        STATE.why.set(CText::of(c"restore"));
    }
    leave_done();
    for e in &STATE.scenes {
        e.clear();
    }
    STATE.mark.clear();
    STATE.armed.set(0);
}
