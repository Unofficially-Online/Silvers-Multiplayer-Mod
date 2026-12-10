//! The TURRET_BOOT status row (C's tboot_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// installed= calls= run= skipped= foreign= why= check=.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("run", STATE.run.load(Ordering::SeqCst));
    row.i64("skipped", STATE.skipped.load(Ordering::SeqCst));
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
}
