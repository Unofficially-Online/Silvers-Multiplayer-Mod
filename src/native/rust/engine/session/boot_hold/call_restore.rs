//! The stop: X4's call of Move back to X4's own word (core/gate.c finish()).
use x4::Ordering;

use super::call_install::swap;
use super::state::STATE;

/// The hold off and the call's original word back; `installed` stays 1 when the swap fails
/// (boot_hold_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() != 0 && swap(STATE.patched_word.get(), STATE.original_word.get()) {
        STATE.installed.set(0);
    }
    STATE.restored.set(i32::from(STATE.installed.get() == 0));
}
