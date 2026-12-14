//! The entry switched to our jump (install) or back with every other thread frozen and none inside the
//! entry's first instruction, and the install for either user, the watch or the hold (C: nrw_window_clear,
//! nrw_switch, nrw_install).
use x4::data::navigation_controller;
use x4::thread::{CONTROL, Handle, sleep};
use x4::{CText, Ordering, gate, image};

use super::c_api;
use super::page_write::{entry, entry_state, page_near, page_ok, page_write, patch_bytes, pins};
use super::state::STATE;
use super::types::{Entry, HEAD, SWITCH_ATTEMPTS};

/// Frozen thread `thread` stands outside the entry's first instruction (its start is a boundary); false when
/// its registers are unreadable.
fn thread_clear(thread: Option<Handle>, at: u64) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip();
    !(rip > at && rip < at + HEAD as u64)
}

/// No frozen thread stands inside the entry's first instruction.
fn window_clear() -> bool {
    let at = entry().value() as u64;
    (0..c_api::frozen_count()).all(|i| thread_clear(c_api::frozen_thread(i), at))
}

/// Our jump at the entry (`install`) or X4's bytes back, every other thread frozen, by the gate's view swap;
/// tried up to SWITCH_ATTEMPTS times; `any` set before an install, cleared when the entry is not left ours.
pub fn switch(install: bool) -> bool {
    let hook = &STATE.hook;
    let (ours, original) = (patch_bytes(), c_api::original());
    if install {
        hook.any.swap(1, Ordering::SeqCst);
    }
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            break;
        }
        if !window_clear() {
            c_api::thaw();
            sleep(1);
            continue;
        }
        let (expected, value) = if install { (original, ours) } else { (ours, original) };
        let ok = c_api::swap_entry(&expected, &value);
        c_api::thaw();
        if ok != install {
            hook.any.swap(0, Ordering::SeqCst);
        }
        return ok;
    }
    if install {
        hook.any.swap(0, Ordering::SeqCst);
    }
    false
}

/// The hook on X4's refresh for either user (the watch, the hold): the UI thread, before the first admitted
/// frame, once; a refusal names its stage.
pub fn install() -> bool {
    let hook = &STATE.hook;
    if hook.installed.is_set() {
        return true;
    }
    if !gate::active()
        || gate::tick() != 0
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || !gate::on_frame_thread()
    {
        hook.stage.set(CText::of(c"state"));
        return false;
    }
    if !pins() {
        hook.stage.set(CText::of(c"pins"));
        return false;
    }
    if entry_state() != Entry::X4 {
        hook.stage.set(CText::of(c"entry"));
        return false;
    }
    if hook.page.get().is_null() {
        hook.page.set(page_near());
    }
    if hook.page.get().is_null() || !page_write() || !page_ok() {
        hook.stage.set(CText::of(c"page"));
        return false;
    }
    hook.selector.set(image::p(navigation_controller::proposed::global::BANK_READ.rva).cast());
    hook.restored.set(false);
    if !switch(true) {
        hook.stage.set(CText::of(c"busy"));
        return false;
    }
    hook.installed.set(true);
    hook.stage.set(CText::of(c"armed"));
    true
}
