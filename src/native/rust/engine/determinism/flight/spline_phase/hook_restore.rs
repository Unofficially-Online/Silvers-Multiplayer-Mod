//! At the stop: the phase opens (a held calculator runs on), the test delay ends, the transform calls and both
//! entries get X4's bytes back when they are still ours (C: scw_restore).
use x4::{CText, Ordering};

use super::c_api;
use super::entry_install::{switch_entries, switch_xform};
use super::site_verify::{entries_state, xform_state};
use super::state::STATE;
use super::types::XFORM_SITES;

/// Restore X4's entries and transform calls; the stage says what stopped it ("restore_foreign", "restore_busy").
pub fn restore() {
    if c_api::phase_on() != 0 {
        c_api::set_phase_on(false);
        if let Some(event) = STATE.phase.event.get() {
            event.set();
        }
    } // a held calculator runs on
    STATE.delay_ms.store(0, Ordering::SeqCst);
    if !STATE.installed.is_set() {
        return;
    }
    let w = &STATE.watch;
    if w.xform_on.is_set() {
        let mut ours = true;
        for i in 0..XFORM_SITES {
            if xform_state(i) != 1 {
                ours = false;
            }
        }
        if !ours {
            w.stage.set(CText::of(c"restore_foreign"));
            return;
        }
        if !switch_xform(false) {
            w.stage.set(CText::of(c"restore_busy"));
            return;
        }
        w.xform_on.set(false);
    }
    if entries_state() != 1 {
        w.stage.set(CText::of(c"restore_foreign"));
        return;
    }
    if switch_entries(false) {
        STATE.installed.set(false);
        STATE.restored.set(true);
        w.stage.set(CText::of(c"restored"));
        c_api::flush();
    } else {
        w.stage.set(CText::of(c"restore_busy"));
    }
}
