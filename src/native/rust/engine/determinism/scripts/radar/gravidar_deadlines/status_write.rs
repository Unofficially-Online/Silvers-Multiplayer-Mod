//! The gravidar_deadlines status row (C: gdl_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// gdl_status: switches, counters, this and the last tick's tallies, admission, failures, stage.
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let now = STATE.now.get();
    let last = STATE.last.get();
    row.int("armed", STATE.armed.raw());
    row.int("installed", STATE.installed.raw());
    row.int("active", STATE.active.load(Ordering::Relaxed));
    row.int("restored", STATE.restored.raw());
    row.i64("calls", counts.calls.load(Ordering::Relaxed));
    row.i64("passed", counts.passed.load(Ordering::Relaxed));
    row.i64("threads", counts.threads.load(Ordering::Relaxed));
    row.i64("nested", counts.nested.load(Ordering::Relaxed));
    row.i64("fields", counts.fields.load(Ordering::Relaxed));
    row.i64("first", counts.first.load(Ordering::Relaxed));
    row.i64("rebased", counts.rebased.load(Ordering::Relaxed));
    row.i64("due", counts.due.load(Ordering::Relaxed));
    row.i64("keyed", counts.keyed.load(Ordering::Relaxed));
    row.i64("unmapped", counts.unmapped.load(Ordering::Relaxed));
    row.i64("native", counts.native.load(Ordering::Relaxed));
    row.i64("unscoped", counts.unscoped.load(Ordering::Relaxed));
    row.i64("passes", counts.passes.load(Ordering::Relaxed));
    row.i64("low", counts.low.load(Ordering::Relaxed));
    row.i64("high", counts.high.load(Ordering::Relaxed));
    row.uint("sectors", STATE.seen_count.get());
    row.u64("cur_tick", now.tick);
    row.u64("cur_calls", now.calls);
    row.u64("cur_passes", now.passes);
    row.u64("cur_keyed", now.keyed);
    row.hex64("cur_dueset", now.dueset);
    row.u64("last_tick", last.tick);
    row.u64("last_calls", last.calls);
    row.u64("last_passes", last.passes);
    row.u64("last_keyed", last.keyed);
    row.hex64("last_dueset", last.dueset);
    row.int("admitted", STATE.admitted.raw());
    row.u64("units_active", STATE.units_active.get());
    row.u64("units_rebased", STATE.units_rebased.get());
    row.i64("failures", counts.failures.load(Ordering::Relaxed));
    row.ctext("stage", STATE.stage.get());
}
