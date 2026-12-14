//! Restore at the stop: the predictor's path given back, the call's displacement swapped back to X4's solver; a
//! site someone else holds keeps our stub, which only passes on (C: osolv_restore).
use x4::CText;

use super::c_api;
use super::site_verify::{page_address, site_state, swap, target_address};
use super::state::STATE;

/// Disarm and give the call back to X4 (C's osolv_restore).
pub fn restore() {
    let switches = &STATE.switches;
    switches.armed.set(false);
    c_api::opred_path_clear();
    if !switches.installed.is_set() {
        return;
    }
    let s = site_state();
    if s == 0 || (s == 1 && swap(page_address(), target_address())) {
        switches.installed.set(false);
        if !switches.failed.is_set() {
            STATE.stage.set(CText::of(c"restored"));
        }
    } else {
        // the site is someone else's: the stub stays, it only passes on
        STATE.stage.set(CText::of(c"restore_foreign"));
    }
}
