//! The EXACT_RECIPROCAL status row (C: xrcp_status).
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{REWRITTEN, WINDOWS};

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.raw());
    row.uint("windows", WINDOWS as u32);
    row.uint("rewritten", REWRITTEN);
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.uint("attempts", STATE.attempts.get());
    row.uint("busy", STATE.busy.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
