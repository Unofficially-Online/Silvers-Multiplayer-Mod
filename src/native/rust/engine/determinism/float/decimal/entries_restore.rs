//! At the stop: X4's bytes back in both entries, only when both still hold our jumps (C: pdec_restore).
use x4::CText;

use super::entries_switch::switch;
use super::site_verify::state_of;
use super::state::STATE;
use super::types::COUNT;

/// Both entries back to X4's bytes; an entry someone else changed leaves both as they are.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if !(0..COUNT).all(|i| state_of(i) == 1) {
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
