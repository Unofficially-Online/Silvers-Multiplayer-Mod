//! The restore at the stop: X4's branches back wherever ours still stand (main thread).
use x4::Ordering;

use super::sites_install::swap;
use super::sites_read::{read_site, read_value};
use super::state::STATE;
use super::types::SITES;

/// Counting off; every site still holding our value back to X4's; a site someone else changed keeps the patch
/// marked (C's nav_cadence_restore).
pub fn restore() {
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() == 0 {
        return;
    }
    if STATE.patched.get() != 0 {
        let mut all = true;
        for i in 0..SITES {
            let value = read_value(i, STATE.mode.get());
            let original = STATE.sites.at(i).original;
            if value == original || read_site(i) == original {
                continue;
            }
            if !swap(i, value, original) {
                all = false;
            }
        }
        if !all {
            return;
        }
        STATE.patched.set(0);
    }
    STATE.restored.set(1);
    STATE.installed.set(0);
}
