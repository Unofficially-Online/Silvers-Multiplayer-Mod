//! The stop: X4's bytes back by compare-and-swap, the lipsync site first; a foreign value stays.
use super::sites_write::{site_write, timer_write};
use super::state::STATE;
use super::types::{LIPSYNC_ORIGINAL, LIPSYNC_PATCHED, LIPSYNC_SITE, TIMER_ORIGINAL, TIMER_PATCHED};

/// Puts both sites back (C's speak_timer_restore); a site holding another value is left and the restore stops.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    if STATE.lipsync_patched.get() != 0 {
        if !site_write(LIPSYNC_SITE, LIPSYNC_PATCHED, LIPSYNC_ORIGINAL) {
            return;
        }
        STATE.lipsync_patched.set(0);
    }
    if STATE.patched.get() != 0 {
        if !timer_write(TIMER_PATCHED, TIMER_ORIGINAL) {
            return;
        }
        STATE.patched.set(0);
    }
    STATE.restored.set(1);
    STATE.installed.set(0);
}
