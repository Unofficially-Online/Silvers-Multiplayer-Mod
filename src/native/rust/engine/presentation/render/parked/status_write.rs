//! The PARKED row, written as C's status calls wrote it (C's park_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// "stage= stride= patched= skipped= drawn= failures= why=".
pub fn status(row: &mut Row<'_>) {
    row.ctext("stage", STATE.stage.get());
    row.uint("stride", STATE.stride.get());
    row.int("patched", STATE.patched.load(Ordering::SeqCst));
    row.u64("skipped", STATE.skipped.get());
    row.u64("drawn", STATE.drawn.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
}
