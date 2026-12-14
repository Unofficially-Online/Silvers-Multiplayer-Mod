//! gate.physics_calls' arming (C's phyc_arm): the code in front of each call and its import (kept C), our pages and
//! stubs (kept C), then both calls pointed at their slots, each with every other thread frozen; a call that cannot
//! be switched puts the ones before it back. UI thread.
use core::ffi::CStr;

use x4::{CText, Ordering, image, os};

use super::c_api;
use super::state::STATE;
use super::types::{CALL_INDIRECT, SITE_BYTES, SITES};

/// The stage named `stage`.
pub fn stage(stage: &'static CStr) {
    STATE.stage.set(CText::of(stage));
}

/// Armed (or already): true. False with the stage naming why: "state", "pins", "page" or "busy".
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if c_api::stats_active() == 0 || image::base().is_null() || os::thread_id() != c_api::ui_thread() {
        stage(c"state");
        return false;
    }
    let want = [c_api::want(0), c_api::want(1)];
    for (i, &wanted) in want.iter().enumerate() {
        if wanted.is_null() || !c_api::site_ok(i, wanted) {
            c_api::set_pin_failed_rva(c_api::site_rva(i));
            stage(c"pins");
            return false;
        }
    }
    if !c_api::page_write(want[1]) {
        stage(c"page");
        return false;
    }
    let mut original = [[0u8; SITE_BYTES]; SITES];
    let mut patched = [[0u8; SITE_BYTES]; SITES];
    for (i, (old, ours)) in original.iter_mut().zip(patched.iter_mut()).enumerate() {
        let at = image::address(c_api::site_rva(i));
        let slot = c_api::slot(i);
        // C's (int32_t)((unsigned char *)&slot - (at + 6)): the low 32 bits (the data page is in reach).
        let distance = (slot.value() as isize).wrapping_sub(at.offset(SITE_BYTES).value() as isize) as i32;
        *old = at.load_plain::<[u8; SITE_BYTES]>();
        ours[..2].copy_from_slice(&CALL_INDIRECT);
        ours[2..].copy_from_slice(&distance.to_le_bytes());
    }
    STATE.original.set(original);
    STATE.patched.set(patched);
    STATE.failures.set(0);
    STATE.restored.set(0);
    STATE.any.swap(1, Ordering::SeqCst);
    for (i, (old, ours)) in original.iter().zip(&patched).enumerate() {
        if !c_api::switch(i, old, ours) {
            let mut left = false;
            for (k, (old_k, ours_k)) in original.iter().zip(&patched).enumerate().take(i).rev() {
                if !c_api::switch(k, ours_k, old_k) {
                    left = true;
                }
            }
            if !left {
                STATE.any.swap(0, Ordering::SeqCst);
            }
            stage(c"busy");
            return false;
        }
    }
    STATE.intact.set(1);
    STATE.installed.set(1);
    stage(c"armed");
    true
}
