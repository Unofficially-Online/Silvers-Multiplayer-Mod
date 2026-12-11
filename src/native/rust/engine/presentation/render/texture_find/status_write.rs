//! The TEXTURE_FIND row, written as C's status calls wrote it (C's txf_status).
use x4::Row;

use super::c_api;
use super::state::STATE;

/// "installed= intact= stage= hits= misses= failures= busy= restored=".
pub fn status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.int("intact", STATE.intact.get());
    row.ctext("stage", STATE.stage.get());
    row.u64("hits", c_api::hits());
    row.u64("misses", c_api::misses());
    row.u64("failures", STATE.failures.get());
    row.uint("busy", STATE.busy.get());
    row.int("restored", STATE.restored.get());
}
