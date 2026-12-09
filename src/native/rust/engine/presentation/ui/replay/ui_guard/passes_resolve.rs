//! The replay's pass asks the guard after its own part: install at the first pass, check at every pass,
//! uninstall behind the window. A failure stops the replay with uiguard_why_text (stop 164).
use x4::state::CText;

use super::c_api;
use super::hooks_install::install_entries;
use super::hooks_restore::restore_entries;
use super::hooks_verify::verify_intact;
use super::state::STATE;

/// The stage "failed", and the first reason kept (uiguard_fail); always false (the pass stops).
fn resolve_failure(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(c"failed"));
    // strcmp of a NULL reason faults in C: so does this.
    if STATE.why_text.get().bytes().expect("uiguard_why_text") == b"-" {
        STATE.why_text.set(CText::of(why));
    }
    false
}

/// The pass at `tick` (uiguard_pass): false = stop, uiguard_why_text says why.
pub fn resolve_pass(tick: u64) -> bool {
    if c_api::guard_armed() == 0 {
        return true;
    }
    if tick > c_api::pilot_stop() {
        STATE.live.set(0);
        if STATE.installed.get() != 0 {
            restore_entries();
            if STATE.restored.get() == 0 {
                return resolve_failure(c"ui_guard_restore");
            }
            STATE.stage.set(CText::of(c"stopped"));
        }
        return true;
    }
    if STATE.installed.get() == 0 {
        if !install_entries() {
            return resolve_failure(c"ui_guard_install");
        }
        STATE.stage.set(CText::of(c"live"));
        return true;
    }
    if !verify_intact() {
        return resolve_failure(c"ui_guard_hook_lost");
    }
    true
}
