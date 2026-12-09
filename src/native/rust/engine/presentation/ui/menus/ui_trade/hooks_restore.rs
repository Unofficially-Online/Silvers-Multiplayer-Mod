//! The hooks out: every entry that still holds our jump gets X4's bytes back (last hook first); restored says
//! whether all of them are X4's again. The replay's restore at the stop closes a scope left open first.
use x4::{CText, patch};

use super::c_api;
use super::hooks_verify::entry_holds;
use super::scope_write::scope_leave;
use super::state::STATE;
use super::types::{ENTRY_BYTES, HOOKS};

/// The entries back that still hold our jump; uitrade_restored says whether all of them are X4's again
/// (uitrade_uninstall).
pub fn uninstall() {
    let page = !STATE.page.get().is_null();
    for hook in (0..HOOKS).rev() {
        if c_api::hook_entry_present(hook) == 0 || !page {
            continue;
        }
        let patched = STATE.patched.at(hook as usize);
        if !entry_holds(hook, &patched) {
            continue;
        }
        let expected = c_api::hook_entry_expected(hook);
        let rva = c_api::hook_entry_rva(hook);
        patch::swap_block(c_api::image_base(), rva, &patched, &expected.bytes()[..ENTRY_BYTES]);
    }
    let mut clean = true;
    for hook in 0..HOOKS {
        if c_api::hook_entry_present(hook) != 0
            && page
            && !entry_holds(hook, &c_api::hook_entry_original(hook).bytes()[..ENTRY_BYTES])
        {
            clean = false;
        }
    }
    STATE.restored.set(i32::from(clean));
    if clean {
        STATE.installed.set(0);
    }
}

/// The replay's restore: the scope closed, the entries X4's again (uitrade_restore).
pub fn restore() {
    if STATE.scope.open.get() != 0 {
        scope_leave();
    }
    if STATE.installed.get() != 0 {
        uninstall();
    }
    if STATE.installed.get() != 0 {
        STATE.stage.set(CText::of(c"restore_refused"));
    }
}
