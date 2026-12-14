//! At the stop: X4's bytes back in every window, only when every window still holds our jump (C: xrcp_restore).
use x4::CText;

use super::site_verify::state_of;
use super::state::STATE;
use super::types::WINDOWS;
use super::windows_install::switch;

/// Every window back to X4's bytes; a window someone else changed leaves all of them as they are.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if !(0..WINDOWS).all(|i| state_of(i) == 1) {
        STATE.stage.set(CText::of(c"restore_foreign"));
        return;
    }
    let r = switch(false);
    if r == 1 {
        STATE.installed.set(false);
        STATE.restored.set(true);
        STATE.stage.set(CText::of(c"restored"));
    } else {
        STATE.stage.set(CText::of(if r < 0 { c"restore_stuck" } else { c"restore_busy" }));
    }
}
