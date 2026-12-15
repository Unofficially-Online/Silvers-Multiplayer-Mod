//! The per-tick checks: the sites still ours and the pinned code unchanged; a failure stays.
use x4::{CText, Ordering};

use super::duration;
use super::pins_verify::pins_verify;
use super::sites_read::{lipsync_read, timer_read};
use super::state::STATE;
use super::types::{LIPSYNC_PATCHED, TIMER_PATCHED};

/// The main thread's tick check (C's speak_timer_check): false once a failure was counted; else the timer site,
/// the lipsync site (while patched) and the pins in that order, the first that changed counted and named.
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if timer_read() != TIMER_PATCHED {
        Some(c"site_changed")
    } else if STATE.lipsync_patched.get() != 0 && lipsync_read() != LIPSYNC_PATCHED {
        Some(c"lipsync_changed")
    } else if !duration::held() {
        Some(c"duration_site")
    } else if !pins_verify() {
        Some(c"block_changed")
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(CText::of(why));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}

/// The timer site is still ours, or was never patched (C's speak_timer_owned).
pub fn owned() -> bool {
    STATE.patched.get() == 0 || timer_read() == TIMER_PATCHED
}
