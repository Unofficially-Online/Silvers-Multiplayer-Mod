//! The ENGINE_REFRESH_RNG status row (C's erng_status).
use x4::{Ordering, Row, gate};

use super::state::STATE;

/// installed= frame= keyed= native= unmapped= fallback= restored= stage= failures= load=.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.u64("frame", gate::tick());
    row.u64("keyed", STATE.keyed.get());
    row.u64("native", STATE.native.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.u64("fallback", STATE.fallback.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.u64("load", STATE.load.get());
    row.key("attach");
    row.append_int(STATE.attach_installed.get());
    row.append_text("/");
    row.append_ctext(STATE.attach_stage.get());
    row.append_text("/");
    row.append_u64(STATE.attach_keyed.get());
}
