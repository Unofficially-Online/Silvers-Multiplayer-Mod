//! The BOOT_HOLD status row (boot_hold_status; one snprintf in C).
use x4::{Ordering, Row};

use super::state::STATE;

/// The row into `row`: its length, 0 when it does not fit in `capacity` bytes (boot_hold_status).
pub fn status(row: &mut Row<'_>, capacity: usize) -> i32 {
    row.append_text("armed=").append_int(STATE.armed.get());
    row.append_text(" installed=").append_int(STATE.installed.get());
    row.append_text(" active=").append_int(STATE.active.load(Ordering::SeqCst));
    row.append_text(" held=").append_u64(STATE.held.get());
    row.append_text(" moves=").append_u64(STATE.moves.get());
    row.append_text(" pending=").append_i64(STATE.pending.get() as i64);
    row.append_text(" admitted=").append_int(STATE.admitted.get());
    row.append_text(" admit_pending=").append_i64(STATE.admit_pending.get() as i64);
    row.append_text(" released=").append_u64(STATE.released.get());
    row.append_text(" release_pending=").append_i64(STATE.release_pending.get() as i64);
    row.append_text(" restored=").append_int(STATE.restored.get());
    row.append_text(" stage=").append_ctext(STATE.stage.get());
    row.append_text(" failures=").append_i64(STATE.failures.load(Ordering::SeqCst));
    let n = row.length();
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}
