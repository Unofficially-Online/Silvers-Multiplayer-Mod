//! The TRAFFIC_SIGNAL status row (C: tsig_status).
use x4::Row;

use super::state::STATE;
use super::types::{SIGNALLED, SPARED};

/// A count of the record behind the stubs (a volatile read; 0 before the arm made the record).
fn live_count(offset: usize) -> u64 {
    let live = STATE.live.get();
    if live.is_null() { 0 } else { live.offset(offset).load_plain::<u64>() }
}

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.raw());
    row.int("intact", STATE.intact.raw());
    row.ctext("stage", STATE.stage.get());
    row.u64("spared", live_count(SPARED));
    row.u64("signalled", live_count(SIGNALLED));
    row.u64("failures", STATE.failures.get());
    row.uint("busy", STATE.busy.get());
    row.int("restored", STATE.restored.raw());
}
