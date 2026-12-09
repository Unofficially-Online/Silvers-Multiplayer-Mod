//! The HAZARD_CHECK status row (C: hzc_status).
use x4::{Ordering, Row};

use super::deadlines_set::tick_hz;
use super::state::STATE;
use super::types::INDEXES;

/// Bytes of each per-place list (C's checks[256] and clicks[256]).
const LIST_BYTES: usize = 256;

/// The two per-place lists, written before the row.
pub struct Lists {
    /// Checks per place, comma-separated.
    checks: [u8; LIST_BYTES],
    /// Its length.
    checks_length: usize,
    /// Clicks per place, comma-separated.
    clicks: [u8; LIST_BYTES],
    /// Its length.
    clicks_length: usize,
}

/// The checks and clicks per place as two lists; None when one does not fit (then C answers 0 and leaves the
/// row's buffer as it was: ten 20-digit counters and nine commas always fit).
pub fn lists_write() -> Option<Lists> {
    let mut lists =
        Lists { checks: [0; LIST_BYTES], checks_length: 0, clicks: [0; LIST_BYTES], clicks_length: 0 };
    let checks = STATE.by_index.checks.get();
    let clicks = STATE.by_index.clicks.get();
    let mut checks_row = Row::begin(&mut lists.checks);
    let mut clicks_row = Row::begin(&mut lists.clicks);
    for i in 0..INDEXES {
        checks_row.append_text(if i != 0 { "," } else { "" });
        checks_row.append_u64(checks[i]);
        clicks_row.append_text(if i != 0 { "," } else { "" });
        clicks_row.append_u64(clicks[i]);
    }
    if !checks_row.fits() || !clicks_row.fits() {
        return None;
    }
    let (checks_length, clicks_length) = (checks_row.len(), clicks_row.len());
    lists.checks_length = checks_length;
    lists.clicks_length = clicks_length;
    Some(lists)
}

/// hzc_status: installed, the counters, the fold, the per-place lists, the period, restored, stage, failures.
pub fn status(row: &mut Row<'_>, lists: &Lists) {
    let counters = &STATE.counters;
    row.int("installed", STATE.installed.raw());
    row.u64("calls", counters.calls.get());
    row.u64("admitted", counters.admitted.get());
    row.u64("blocked", counters.blocked.get());
    row.u64("checks", counters.checks.get());
    row.u64("warnings", counters.warnings.get());
    row.u64("clicks", counters.clicks.get());
    row.u64("held", counters.held.get());
    row.u64("last_check", counters.last_check.get());
    row.hex64("set", counters.set.get());
    row.u64("unreadable", counters.unreadable.get());
    row.chars("by_index", &lists.checks[..lists.checks_length]);
    row.chars("clicks_by_index", &lists.clicks[..lists.clicks_length]);
    row.uint("period", tick_hz());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
}
