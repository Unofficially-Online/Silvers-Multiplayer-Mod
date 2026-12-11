//! The gate tick's look at the two calls and the stop's restore of X4's bytes (C's phyc_check, phyc_restore): main
//! thread. The pages stay (a thread may stand in a stub, or behind it in SetEvent).
use x4::{Ordering, image};

use super::c_api;
use super::pin_view::holds;
use super::session_arm::stage;
use super::state::STATE;

/// A site that no longer holds our call is counted once (failures) and the module is no longer intact.
pub fn check() {
    if STATE.installed.get() == 0 || STATE.intact.get() == 0 {
        return;
    }
    let patched = STATE.patched.get();
    for (i, ours) in patched.iter().enumerate() {
        if !holds(image::address(c_api::site_rva(i)), ours) {
            STATE.intact.set(0);
            stage(c"site_changed");
            STATE.failures.set(STATE.failures.get().wrapping_add(1));
            return;
        }
    }
}

/// X4's bytes back at every site that does not hold them yet, the last site first; a site that holds neither
/// X4's bytes nor ours stays ("restore_foreign").
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    let patched = STATE.patched.get();
    let original = STATE.original.get();
    let mut clean = true;
    for (i, (old, ours)) in original.iter().zip(&patched).enumerate().rev() {
        let at = image::address(c_api::site_rva(i));
        if holds(at, old) {
            continue;
        }
        if !holds(at, ours) || !c_api::switch(i, ours, old) {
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
