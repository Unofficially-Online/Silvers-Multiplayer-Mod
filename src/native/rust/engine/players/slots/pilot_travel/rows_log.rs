//! The status ring: one row per rule that ran for a slot's ship.
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::ROWS;

/// Logs a row: tick, site, slot, the activity before and after, the mode (ptrv_note; truncating casts as C's).
pub fn note(site: u32, k: u32, before: i32, after: i32, mode: u8) {
    let n = STATE.counts.row_count.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.rows[(n as u64 % ROWS as u64) as usize];
    row.tick.set(c_api::issued());
    row.site.set(site as u8);
    row.slot.set(k as u8);
    row.before.set(before as u8);
    row.after.set(after as u8);
    row.mode.set(mode);
}
