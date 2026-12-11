//! Arming on the UI thread before the first admitted frame: the pins, X4's first bytes of each entry, the stub
//! page, then both entries switched to ours (C: pdec_arm).
use x4::os::thread_id;
use x4::{CText, Ordering};

use super::c_api;
use super::entries_switch::switch;
use super::jump_bytes::entry_at;
use super::page_write::fill;
use super::site_verify::pins_ok;
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES};

/// Refused at `why`; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Both entries to our jump; true armed (an armed module answers whether the gate is active).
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
    if !pins_ok() {
        return refuse(c"pins");
    }
    for i in 0..COUNT {
        STATE.original.set_at(i, entry_at(i).load_plain::<[u8; JUMP_BYTES]>()); // raw, just pinned
    }
    if !fill() {
        return refuse(c"page");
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
