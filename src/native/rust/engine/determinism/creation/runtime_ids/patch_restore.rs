//! The stop: the Remove hook stands down and X4's entry word goes back.
use x4::Ordering;

use super::c_api;
use super::state::STATE;

/// Take the patch back (C's rid_restore).
pub fn restore() {
    super::ui_locks::restore();
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() != 0 && c_api::swap(STATE.patched_word.get(), STATE.original_word.get()) != 0 {
        STATE.installed.set(0);
        STATE.restored.set(1);
    }
}
