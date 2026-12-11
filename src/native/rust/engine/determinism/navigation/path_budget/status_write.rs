//! The PATH_BUDGET status row (C: pbud_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.raw());
    row.uint("n", STATE.n.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.uint("busy", STATE.busy.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
