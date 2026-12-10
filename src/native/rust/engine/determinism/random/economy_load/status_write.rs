//! The ECONOMY_LOAD_RNG status row (C's eco_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// installed= calls= keyed= unmapped= threads= draws= keyset= nextset= restored= stage= failures=.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("keyed", STATE.keyed.load(Ordering::SeqCst));
    row.i64("unmapped", STATE.unmapped.load(Ordering::SeqCst));
    row.i64("threads", STATE.threads.load(Ordering::SeqCst));
    row.u64("draws", STATE.draws.get());
    row.hex64("keyset", STATE.keyset.get());
    row.hex64("nextset", STATE.nextset.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
