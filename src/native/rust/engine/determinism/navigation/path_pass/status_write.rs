//! The PATH_PASS status row (C: ppass_status): own passes, X4's passes and why, events, the 'check' counts.
use x4::Row;

use super::c_api;
use super::pass_run::check_failures;
use super::state::STATE;

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let mode = match STATE.mode.get() {
        2 => "check",
        0 => "off",
        _ => "own",
    };
    row.text("mode", mode);
    row.int("installed", STATE.installed.raw());
    row.u64("own", counts.own.get());
    row.u64("moved", counts.moved.get());
    row.u64("sizes", counts.sizes.get());
    row.u64("slot", counts.slot.get());
    row.u64("walk", counts.walk.get());
    row.u64("outside", counts.outside.get());
    row.u64("new", counts.new.get());
    row.u64("events", counts.events_sum.get());
    row.u64("tail_us", c_api::tail_us());
    row.u64("sum_head_us", counts.sum_head_us.get());
    row.u64("sum_tail_us", c_api::sum_tail_us());
    row.u64("checks", counts.checks.get());
    row.u64("check_set", counts.check_set.get());
    row.u64("check_key", counts.check_key.get());
    row.u64("check_tail", counts.check_tail.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.u64("failures", check_failures());
}
