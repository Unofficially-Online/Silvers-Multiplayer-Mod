//! The PHYSICS_CALLS row, written as C's status calls wrote it (C's phyc_status).
use x4::Row;

use super::c_api;
use super::state::STATE;

/// "installed= intact= stage= yields= spared= signalled= failures= busy= restored=".
pub fn status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.int("intact", STATE.intact.get());
    row.ctext("stage", STATE.stage.get());
    row.u64("yields", c_api::yields());
    row.u64("spared", c_api::spared());
    row.u64("signalled", c_api::signalled());
    row.u64("failures", STATE.failures.get());
    row.uint("busy", STATE.busy.get());
    row.int("restored", STATE.restored.get());
}
