//! Arming on the UI thread before the first admitted frame: the library's known answer, the pins, X4's first five
//! bytes, the stub page, the CRT's FMA3 switch for the row, then every entry switched to ours (C: pmath_arm).
use x4::data::crt::global::USE_FMA3;
use x4::image::read_global;
use x4::os::thread_id;
use x4::{CText, Ordering};

use super::bytes_write::entry_at;
use super::c_api;
use super::entries_install::switch;
use super::page_write::{alloc_page, write_page};
use super::site_verify::{page_ok, pins_ok};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES};

/// Refused at `why`; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Every entry to our jump; true armed (an armed module answers whether the gate is active).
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
    STATE.kat_value.set(c_api::x4pm_kat());
    if STATE.kat_value.get() != c_api::kat_expected() {
        return refuse(c"kat");
    }
    if !pins_ok() {
        return refuse(c"pins");
    }
    let mut original = STATE.original.get();
    for (i, bytes) in original.iter_mut().enumerate().take(COUNT) {
        *bytes = entry_at(i).load_plain::<[u8; JUMP_BYTES]>(); // raw, just pinned
    }
    STATE.original.set(original);
    if STATE.page.get().is_null() {
        STATE.page.set(alloc_page());
    }
    if STATE.page.get().is_null() || !write_page() || !page_ok() {
        return refuse(c"page");
    }
    if let Some(flag) = read_global::<i32>(&USE_FMA3) {
        STATE.fma3.set(flag);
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
