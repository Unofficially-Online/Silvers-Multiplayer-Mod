//! At the stop, before the bullet module's restore: sampling off, X4's jne back (C's bullet_cadence_restore); a
//! foreign value at the site stays and the module stays installed.
use core::sync::atomic::Ordering;

use super::site_read;
use super::state::STATE;
use super::types::*;

/// Sampling off first, then X4's bytes back and disarmed; nothing more when the site holds a foreign value.
pub fn patch_restore() {
    STATE.active.swap(0, Ordering::SeqCst);
    if !STATE.installed.is_set() {
        return;
    }
    if STATE.patched.is_set() {
        if !site_read::site_swap(PATCHED, ORIGINAL) {
            return;
        }
        STATE.patched.set(false);
    }
    STATE.restored.set(true);
    STATE.installed.set(false);
}
