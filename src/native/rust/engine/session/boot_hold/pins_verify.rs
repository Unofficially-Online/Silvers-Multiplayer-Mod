//! The boot hold's checks of X4's code: the caller and Move's prologue as pinned, and the call's word still ours.
use x4::data::{ai_director, universe};
use x4::{image, pin_ok};

use super::state::STATE;

/// The caller's three loads and the call, and Move's wake-vector prologue, as the hold expects them
/// (boot_hold_pinned).
pub fn pinned() -> bool {
    pin_ok(&universe::proposed::pin::FRAME_UPDATE_AI_MOVE_CALLER_PIN)
        && pin_ok(&ai_director::proposed::pin::MOVE_WAKE_PROLOGUE)
}

/// Nothing installed, or the call's word still holds our patched word: a plain read as C's (boot_hold_owned).
pub fn owned() -> bool {
    STATE.installed.get() == 0
        || image::address(universe::proposed::site::FRAME_UPDATE_AI_MOVE_CALL_WORD.rva).load_plain::<u64>()
            == STATE.patched_word.get()
}
