//! The nav_player status row (C: nav_player_status).
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::TICK_NONE;

/// nav_player_status: installed, the frame and its calls, the branch counters, rows, restored, stage, failures.
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let tick = STATE.tick.get();
    row.int("installed", STATE.installed.raw());
    row.u64("frame", if tick == TICK_NONE { 0 } else { tick });
    row.u64("frame_calls", if tick == c_api::stats_issued() { STATE.frame_admitted.get() } else { 0 });
    row.i64("calls", STATE.calls.load(Ordering::Relaxed));
    row.u64("admitted", counts.admitted.get());
    row.u64("manual", counts.manual.get());
    row.u64("parked", counts.parked.get());
    row.u64("scoped", counts.scoped.get());
    row.u64("unscoped", counts.unscoped.get());
    row.u64("drawn", counts.drawn.get());
    row.u64("rows", counts.rows.get());
    row.u64("unmapped", counts.unmapped.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
}
