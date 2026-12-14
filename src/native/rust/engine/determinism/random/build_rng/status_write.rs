//! The BUILD_RNG status row (C's brng_status).
use x4::{Ordering, Row, gate};

use super::state::STATE;

/// installed= frame= keyed= loading= native= unmapped= fallback= restored= stage= failures=.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.u64("frame", gate::tick());
    row.u64("keyed", STATE.keyed.get());
    row.u64("loading", STATE.loading.get());
    row.u64("native", STATE.native.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.u64("fallback", STATE.fallback.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
