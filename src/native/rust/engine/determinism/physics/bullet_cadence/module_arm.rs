//! Arming, once on the UI thread before the first admitted frame, with the bullet module installed and owned:
//! pins, the site, the counters reset, the site swapped to our jmp in mode 'every' (C's bullet_cadence_arm).
use core::ffi::CStr;
use core::sync::atomic::Ordering;

use x4::{CText, gate, os};

use super::state::STATE;
use super::types::*;
use super::{c_api, dll_find, pins_verify, site_read};

/// Record why arming stopped; always false.
fn refuse(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Every counter, the frame mark and the restored flag as before a first arming.
fn counters_reset() {
    for counts in STATE.frame.iter().chain(&STATE.total) {
        counts.clear();
    }
    STATE.tick.set(u64::MAX);
    STATE.first_later.set(0);
    STATE.unreadable.set(0);
    STATE.restored.set(false);
}

/// Arm in `mode` (types::mode); true when armed now, or already armed in that mode while a session runs (an
/// identical rerun after a loading-UI reload) (C's bullet_cadence_arm).
pub fn module_arm(mode: i32) -> bool {
    if STATE.installed.is_set() {
        return gate::active() && mode == STATE.mode.get();
    }
    if (mode != mode::EVERY && mode != mode::OBSERVE)
        || !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    if c_api::bullet_installed() == 0 || c_api::bullet_owned() == 0 {
        return refuse(c"bullet_module");
    }
    if dll_find::foreign_dll_find() {
        return refuse(c"foreign_module");
    }
    if !pins_verify::pins_verify() {
        return refuse(c"pins");
    }
    if site_read::site_read() != ORIGINAL {
        return refuse(c"site");
    }
    counters_reset();
    if mode == mode::EVERY {
        if !site_read::site_swap(ORIGINAL, PATCHED) {
            return refuse(c"cas");
        }
        STATE.patched.set(true);
    }
    STATE.mode.set(mode);
    STATE.installed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    STATE.active.swap(1, Ordering::SeqCst);
    true
}
