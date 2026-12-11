//! The gate tick's look at the two jumps and the stop's restore of X4's bytes (C's txf_check, txf_restore): main
//! thread. The pages stay (a thread may be in a stub).
use x4::{Ordering, image};

use super::c_api;
use super::copies_filter::holds;
use super::session_arm::stage;
use super::state::STATE;
use super::types::SITES;

/// A site that no longer holds our jump is counted once (failures) and the module is no longer intact.
pub fn check() {
    if STATE.installed.get() == 0 || STATE.intact.get() == 0 {
        return;
    }
    let patched = STATE.patched.get();
    for (i, &(rva, size)) in SITES.iter().enumerate() {
        if !holds(image::address(rva), &patched[i][..size]) {
            STATE.intact.set(0);
            stage(c"site_changed");
            STATE.failures.set(STATE.failures.get().wrapping_add(1));
            return;
        }
    }
}

/// X4's bytes back at every site that does not hold them yet; a site that holds neither stays ("restore_foreign").
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    let patched = STATE.patched.get();
    let mut clean = true;
    for (i, &(rva, size)) in SITES.iter().enumerate() {
        let head = c_api::head(i);
        if holds(image::address(rva), &head[..size]) {
            continue;
        }
        if !c_api::switch(i, &patched[i], &head) {
            clean = false;
        }
    }
    if !clean {
        stage(c"restore_foreign");
        STATE.intact.set(0);
        return;
    }
    STATE.any.swap(0, Ordering::SeqCst);
    STATE.installed.set(0);
    STATE.restored.set(1);
    stage(c"restored");
}
