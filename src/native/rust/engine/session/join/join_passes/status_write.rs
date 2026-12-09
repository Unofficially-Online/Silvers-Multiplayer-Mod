//! The status fields " passes_admit=armed/done why= steps= kicks= us=" (C's jpass_status).
use core::ffi::c_int;

use x4::Row;

use super::state::STATE;

/// Writes the fields: snprintf's answer (the whole length, also when cut; -1 failed). A NULL why prints "(null)".
pub fn write_status(row: &mut Row<'_>) -> c_int {
    row.append_text(" passes_admit=").append_int(STATE.armed.raw());
    row.append_text("/").append_int(STATE.done.raw());
    row.append_text(" why=").append_ctext(STATE.why.get());
    row.append_text(" steps=").append_u64(STATE.steps.get());
    row.append_text(" kicks=").append_u64(STATE.kicks.get());
    row.append_text(" us=").append_u64(STATE.wait_us.get());
    row.length()
}
