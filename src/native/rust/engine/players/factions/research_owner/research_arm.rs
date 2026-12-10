//! Arming before the first tick (after the stock slots armed) and the restore at the session's end.
use x4::CText;

use super::c_api;
use super::libraries_apply::close;
use super::sites_install::{install, uninstall};
use super::sites_verify::notices_check;
use super::state::STATE;

/// gate.research_per_faction(1): the sites, the notices' check; true armed (rsch_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return true;
    }
    let base = c_api::pnat_base();
    if base.is_null() {
        STATE.why.set(CText::of(c"no_image"));
        return false;
    }
    if !install() {
        return false;
    }
    STATE.notices_ok.set(notices_check(c_api::pnat_base()));
    STATE.armed.set(true);
    STATE.why.set(CText::of(c"-"));
    true
}

/// The session's end (uirep_restore): a library still exchanged goes back, then the calls (rsch_restore).
pub fn restore() {
    if STATE.open.get() != 0 {
        close(STATE.open.get());
    }
    STATE.pending.set(0);
    if STATE.armed.is_set() && uninstall() {
        STATE.armed.set(false);
    }
}
