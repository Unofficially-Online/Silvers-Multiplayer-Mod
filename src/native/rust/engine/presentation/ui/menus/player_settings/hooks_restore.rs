//! The entries X4's again: the uninstall of every jump still ours, a failure's reason, and the replay's restore.
use core::ffi::CStr;

use x4::{CText, os, patch};

use super::c_api;
use super::hooks_verify::{Entry, entry_of, hook_rva};
use super::scopes_restore::unwind_all;
use super::state::STATE;
use super::types::HOOKS;

/// The entries back that still hold our jump; `restored` says whether all of them are X4's again
/// (pss_uninstall).
pub fn uninstall() {
    for hook in 0..HOOKS {
        if (STATE.done.get() >> hook) & 1 == 0 {
            continue;
        }
        let patched = STATE.patched.at(hook as usize);
        if entry_of(hook) == Entry::Ours
            && patch::swap_block(c_api::image_base(), hook_rva(hook), &patched, &c_api::hook_original(hook))
        {
            STATE.done.set(STATE.done.get() & !(1 << hook));
        }
    }
    STATE.restored.set(i32::from(STATE.done.get() == 0));
    if STATE.done.get() == 0 {
        STATE.installed.set(0);
    }
}

/// The stage says failed; the first failure's reason stays (pss_fail). Always false.
pub fn fail(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(c"failed"));
    if STATE.why.get().is(c"-") {
        STATE.why.set(CText::of(why));
    }
    false
}

/// The replay's restore: the scopes closed, the entries X4's again (pss_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    c_api::set_present_hook(0);
    if os::thread_id() == c_api::ui_thread() {
        unwind_all();
    }
    if STATE.installed.get() != 0 {
        uninstall();
    }
    if STATE.installed.get() != 0 {
        STATE.stage.set(CText::of(c"restore_refused"));
    } else if !STATE.stage.get().is(c"failed") {
        STATE.stage.set(CText::of(c"stopped"));
    }
}
