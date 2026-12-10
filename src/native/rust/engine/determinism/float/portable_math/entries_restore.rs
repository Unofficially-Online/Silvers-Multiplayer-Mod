//! At the stop: X4's bytes back in every entry, unless one holds something else (C: pmath_restore).
use x4::CText;

use super::entries_install::switch;
use super::site_verify::state_of;
use super::state::STATE;
use super::types::COUNT;

/// Every entry back to X4's bytes; a foreign entry leaves them all ours and says so in the stage.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if (0..COUNT).any(|i| state_of(i) != 1) {
        STATE.stage.set(CText::of(c"restore_foreign"));
        return;
    }
    let r = switch(false);
    if r == 1 {
        STATE.installed.set(false);
        STATE.restored.set(true);
        STATE.stage.set(CText::of(c"restored"));
    } else if r < 0 {
        STATE.stage.set(CText::of(c"restore_stuck"));
    } else {
        STATE.stage.set(CText::of(c"restore_busy"));
    }
}
