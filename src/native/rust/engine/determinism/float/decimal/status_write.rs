//! The DECIMAL status row (C: pdec_status).
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::COUNT;

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.raw());
    row.uint("readers", COUNT as u32);
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.uint("busy", STATE.busy.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
