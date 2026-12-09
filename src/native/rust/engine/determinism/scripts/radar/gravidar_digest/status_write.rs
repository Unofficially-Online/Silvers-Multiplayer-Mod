//! The status row of gate.gravidar_digest_frame.
use core::ffi::c_int;
use core::sync::atomic::Ordering;

use x4::Row;

use super::state::STATE;

/// Two counters as "a/b".
fn pair(row: &mut Row<'_>, key: &str, values: [u64; 2]) {
    row.key(key);
    row.append_u64(values[0]);
    row.append_text("/");
    row.append_u64(values[1]);
}

/// Two digests as "a/b" in hex.
fn pair_hex(row: &mut Row<'_>, key: &str, values: [u64; 2]) {
    row.key(key);
    row.append_hex64(values[0]);
    row.append_text("/");
    row.append_hex64(values[1]);
}

/// tick= units= unmapped= factors= times= classes= active= ... table= table_full= row_drop=.
pub fn status(row: &mut Row<'_>) -> c_int {
    let rows = STATE.rows.load(Ordering::SeqCst);
    let tick = STATE.tick.get();
    row.u64("tick", if tick == u64::MAX { 0 } else { tick });
    row.u64("units", STATE.units.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.hex64("factors", STATE.factors.get());
    row.hex64("times", STATE.times.get());
    row.hex64("classes", STATE.classes.get());
    pair(row, "active", STATE.active.get());
    pair_hex(row, "active_digest", STATE.active_digest.get());
    pair(row, "active_unmapped", STATE.active_unmapped.get());
    row.ctext("stage", STATE.stage.get());
    row.u64("passive", STATE.passive.get());
    row.u64("sectors", STATE.sectors.get());
    row.u64("sector_unmapped", STATE.sector_unmapped.get());
    row.hex64("deadlines", STATE.deadlines.get());
    row.hex64("attention", STATE.attention.get());
    row.i64("rows", rows);
    row.uint("row_ticks", STATE.row_ticks.get());
    row.u64("table", STATE.table_count.get());
    row.u64("table_full", STATE.table_full.get());
    row.u64("row_drop", STATE.row_drop.get());
    row.end()
}
