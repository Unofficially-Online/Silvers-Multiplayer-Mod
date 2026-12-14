//! The status fields " jpctl=armed:written:why" (C's jpctl_status), part of the probe's join line.
use core::ffi::c_int;

use x4::Row;

use super::state::STATE;

/// Writes the fields: snprintf's answer (the whole length, also when cut; -1 failed). A NULL why prints "(null)".
pub fn write_status(row: &mut Row<'_>) -> c_int {
    row.append_text(" jpctl=").append_int(STATE.armed.raw());
    row.append_text(":").append_u64(STATE.written.get());
    row.append_text(":").append_ctext(STATE.why.get());
    row.length()
}
