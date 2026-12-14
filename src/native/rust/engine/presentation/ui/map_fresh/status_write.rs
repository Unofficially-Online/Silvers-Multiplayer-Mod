//! The MAP_FRESH status row: the refresh counts and what this client's map asked for.
use core::sync::atomic::Ordering::SeqCst;

use x4::Row;

use super::c_api;
use super::state::STATE;

/// added= missing= faults= asked=sector:N,highway:N,other:N,full:N (mfresh_status).
pub fn status(row: &mut Row) {
    row.i64("added", STATE.added.load(SeqCst));
    row.i64("missing", STATE.missing.load(SeqCst));
    row.i64("faults", STATE.faults.load(SeqCst));
    row.key("asked");
    row.append_text("sector:");
    row.append_i64(c_api::asked_sector());
    row.append_text(",highway:");
    row.append_i64(c_api::asked_highway());
    row.append_text(",other:");
    row.append_i64(c_api::asked_other());
    row.append_text(",full:");
    row.append_i64(c_api::wants_full());
}
