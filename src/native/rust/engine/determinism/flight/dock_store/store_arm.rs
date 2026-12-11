//! Arming on the UI thread before the snapshot load and the first admitted step: the pins, then the install
//! (C: dks_arm).
use x4::CText;
use x4::os::thread_id;

use super::c_api;
use super::calls_install::install;
use super::state::STATE;

/// Refused at `why`; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// Our rules at the nine calls (`observe`: count only); true armed (an armed module answers whether the gate is
/// active).
pub fn arm(observe: i32) -> bool {
    if STATE.installed.get() != 0 {
        return c_api::stats_active() != 0;
    }
    if c_api::stats_active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || thread_id() != c_api::ui_thread()
    {
        return refuse(c"late");
    }
    if !c_api::pins() {
        return refuse(c"pins");
    }
    STATE.observe.set(observe);
    install()
}
