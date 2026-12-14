//! The ids= field of the join's status: "<stage>,<nodes>/<conns>/<noid>,<placed>/<refused>,<equal>/<other>,
//! <load list allocations>/<its free slots>,<appended>,<skipped>".
use x4::{Ordering, Row};

use super::c_api::{load_list_allocs, load_list_free};
use super::state::STATE;

/// Writes the field into `row` (C's join_ids_status): its length, or 0 when it does not fit.
pub fn write_status(mut row: Row<'_>) -> i32 {
    let count = |c: &x4::AtomicI64| c.load(Ordering::Relaxed);
    row.append_ctext(STATE.stage.get());
    row.append_text(",").append_i64(count(&STATE.nodes));
    row.append_text("/").append_i64(count(&STATE.conns));
    row.append_text("/").append_i64(count(&STATE.noid));
    row.append_text(",").append_i64(count(&STATE.placed));
    row.append_text("/").append_i64(count(&STATE.refused));
    row.append_text(",").append_i64(count(&STATE.equal));
    row.append_text("/").append_i64(count(&STATE.other));
    row.append_text(",").append_u64(load_list_allocs());
    row.append_text("/").append_uint(load_list_free());
    row.append_text(",").append_i64(count(&STATE.appended));
    row.append_text(",").append_i64(count(&STATE.skipped));
    row.end()
}
