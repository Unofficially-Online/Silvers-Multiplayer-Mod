//! At the stop: X4's jne back (C's cr_restore); a foreign value at the site stays.
use super::c_api;
use super::state::STATE;
use super::types::*;

/// Put X4's bytes back and disarm; nothing when the site holds a foreign value (C's cr_restore).
pub fn patch_restore() {
    if !STATE.armed.is_set() {
        return;
    }
    if STATE.patched.is_set() {
        if c_api::site_swap(PATCHED, ORIGINAL) == 0 {
            return;
        }
        STATE.patched.set(false);
    }
    STATE.restored.set(true);
    STATE.armed.set(false);
}
