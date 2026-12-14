//! Travel snapshot's published receipt and timing row.
use x4::Row;

use super::c_api;
use super::state::STATE;

/// Append the status fields in the order consumed by the gate and status dump.
pub fn write_status(row: &mut Row<'_>) {
    row.int("armed", c_api::active());
    row.int("installed", c_api::installed.get());
    row.int("read", c_api::read_installed.get());
    row.u64("tick", c_api::tick.get());
    row.u64("frames", c_api::frames());
    row.u64("agents", STATE.agents.get());
    row.u64("new", STATE.fresh.get());
    row.u64("flagged", STATE.flagged.get());
    row.hex64("snapshot", STATE.hash.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.u64("unmapped_flagged", STATE.unmapped_flagged.get());
    row.u64("jobs", STATE.jobs.get());
    row.u64("pass_us", STATE.pass.last.get());
    row.u64("max_pass_us", STATE.pass.peak.get());
    row.u64("snap_us", STATE.snapshot.last.get());
    row.u64("max_snap_us", STATE.snapshot.peak.get());
    row.u64("wait_us", STATE.wait.last.get());
    row.u64("max_wait_us", STATE.wait.peak.get());
    row.int("restored", c_api::restored.get());
    row.ctext("stage", c_api::current_stage());
    row.i64("failures", c_api::failures());
    row.u64("lookups", c_api::lookups.get());
    row.u64("id_hits", c_api::id_hits.get());
    row.u64("created", STATE.created.get());
}
