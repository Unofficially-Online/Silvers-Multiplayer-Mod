//! The window's status row: "lookahead=<k> ready= ahead_max= idle= resends= stale= duplicates=" and, once a permit
//! carried a drop, " dropped=<mask>". The text is C's snprintf's, byte for byte.
use core::ffi::c_int;

use x4::Row;

use super::c_api::window_k;
use super::state::STATE;

/// Writes the row (C's lookahead_status): its length, or 0 when it does not fit or could not be made.
pub fn write_status(row: &mut Row<'_>, capacity: usize) -> c_int {
    row.append_text("lookahead=").append_uint(window_k());
    row.append_text(" ready=").append_u64(STATE.ready.get());
    row.append_text(" ahead_max=").append_u64(STATE.ahead_max_ticks.get());
    row.append_text(" idle=").append_u64(STATE.idle.get());
    row.append_text(" resends=").append_u64(STATE.resends.get());
    row.append_text(" stale=").append_u64(STATE.stale.get());
    row.append_text(" duplicates=").append_u64(STATE.duplicates.get());
    let n = row.length();
    let dropped = STATE.dropped_mask.get();
    if n > 0 && (n as usize) < capacity && dropped != 0 {
        row.append_text(" dropped=").append_hex_digits(dropped, 2);
    }
    let n = row.length();
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}
