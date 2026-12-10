//! The SPEAK_TIMER status row.
use x4::{Ordering, Row};

use super::sites_read::{lipsync_read, timer_read};
use super::state::STATE;

/// installed, site, restored, stage, failures, lipsync (C's speak_timer_status).
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get())
        .hex_digits("site", u32::from(timer_read()), 4)
        .int("restored", STATE.restored.get())
        .ctext("stage", STATE.stage.get())
        .i64("failures", STATE.failures.load(Ordering::SeqCst))
        .hex_digits("lipsync", u32::from(lipsync_read()), 4);
}
