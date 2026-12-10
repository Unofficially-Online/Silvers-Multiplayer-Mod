//! Arming on the UI thread before the first admitted frame: the pins (X4's bytes of every window), the region,
//! every window still X4's, then every window switched to ours (C: xrcp_arm).
use x4::os::thread_id;
use x4::{CText, Ordering};

use super::c_api;
use super::region_write::build;
use super::site_verify::{pins_ok, state_of};
use super::state::STATE;
use super::types::WINDOWS;
use super::windows_install::switch;

/// Refused at `why`; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Every window to our jump; true armed (an armed module answers whether the gate is active).
pub fn arm() -> bool {
    if STATE.installed.is_set() {
        return c_api::stats_active() != 0;
    }
    if c_api::stats_active() == 0
        || c_api::stats_issued() != 0
        || (c_api::boot_mode() != 0 && c_api::boot_phase() != 0)
        || thread_id() != c_api::ui_thread()
    {
        return refuse(c"state");
    }
    if STATE.any.load(Ordering::SeqCst) != 0 {
        return refuse(c"stuck");
    }
    if !pins_ok() {
        return refuse(c"pins");
    }
    if !build() {
        return refuse(c"build");
    }
    if (0..WINDOWS).any(|i| state_of(i) != 0) {
        return refuse(c"site");
    }
    STATE.failures.store(0, Ordering::SeqCst);
    STATE.restored.set(false);
    let r = switch(true);
    if r != 1 {
        if r < 0 {
            STATE.stage.set(CText::of(c"stuck"));
            STATE.failures.fetch_add(1, Ordering::SeqCst);
        } else {
            STATE.stage.set(CText::of(c"busy"));
        }
        return false;
    }
    STATE.installed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
