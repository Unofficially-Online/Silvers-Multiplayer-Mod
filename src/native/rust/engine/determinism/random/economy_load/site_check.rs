//! The site while armed (C's eco_owned, eco_check and eco_restore): still ours every gate tick, X4's call back at
//! the stop.
use x4::{CText, Ordering};

use super::c_api;
use super::schedule_keyed::fail;
use super::state::STATE;
use super::types::{SITE_ORIGINAL, SITE_OURS};

/// Not armed, or the site calls our page and the page holds our stub.
pub fn owned() -> bool {
    STATE.installed.get() == 0 || (c_api::site_state() == SITE_OURS && c_api::stub_ok())
}

/// Every gate tick: false stops the gate (177) and stays false.
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if !owned() {
        Some(CText::of(c"site_changed"))
    } else if !c_api::pins() {
        Some(CText::of(c"block_changed"))
    } else {
        None
    };
    if let Some(why) = why {
        fail(why);
        return false;
    }
    true
}

/// At the stop: X4's displacement back; also done when the site already calls X4's schedule.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    if (c_api::site_state() == SITE_OURS && c_api::swap(false)) || c_api::site_state() == SITE_ORIGINAL {
        STATE.installed.set(0);
        STATE.restored.set(1);
    }
}
