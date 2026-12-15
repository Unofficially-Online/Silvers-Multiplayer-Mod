//! The site while armed (C's erng_owned, erng_check and erng_restore): still ours every gate tick, X4's call
//! back at the stop.
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::SITE_OURS;

/// Not swapped, or the site calls our page and the page holds our trampoline.
pub fn owned() -> bool {
    (STATE.done.get() == 0 || (c_api::site_state() == SITE_OURS && c_api::trampoline_ok()))
        && c_api::attach_owned()
}

/// Every gate tick on the main thread; false stops the gate (136) and stays false.
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if !owned() {
        Some(CText::of(c"site_changed"))
    } else if !c_api::pins() {
        Some(CText::of(c"block_changed"))
    } else if c_api::attach_changed() {
        Some(CText::of(c"attach_changed"))
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(why);
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}

/// At the stop: X4's displacement back; installed ends once the site is no longer ours.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    c_api::attach_restore();
    if STATE.done.get() != 0 && c_api::site_state() == SITE_OURS && c_api::swap(false) {
        STATE.done.set(0);
    }
    if STATE.done.get() == 0 {
        STATE.installed.set(0);
        STATE.restored.set(1);
    }
}
