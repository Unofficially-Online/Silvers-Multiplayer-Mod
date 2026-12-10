//! The MD_TIMED_RNG status row.
use x4::{Ordering, Row};

use super::sites_count::sites_count;
use super::state::STATE;

/// armed, sites, timed_calls, wait_calls, raise_calls, foreign, restored, failures (C's md_timed_status).
pub fn status_write(row: &mut Row<'_>) {
    row.int("armed", STATE.armed.get())
        .uint("sites", sites_count())
        .i64("timed_calls", STATE.calls[0].load(Ordering::SeqCst))
        .i64("wait_calls", STATE.calls[1].load(Ordering::SeqCst))
        .i64("raise_calls", STATE.calls[2].load(Ordering::SeqCst))
        .i64("foreign", STATE.foreign.load(Ordering::SeqCst))
        .int("restored", STATE.restored.get())
        .i64("failures", STATE.failures.load(Ordering::SeqCst));
}
