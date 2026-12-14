//! The GATE_SWEEP status row (C's gsw_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// Write the row's fields in C's order.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.i64("updates", STATE.updates.load(Ordering::SeqCst));
    row.i64("crossings", STATE.crossings.load(Ordering::SeqCst));
    row.i64("taken", STATE.taken.load(Ordering::SeqCst));
    row.i64("fired", STATE.fired.load(Ordering::SeqCst));
    row.i64("left", STATE.left.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
}
