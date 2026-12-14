//! The reload_hold= field of UI_REPLAY_STATUS, as C's snprintf wrote it (C's uirh_status).
use x4::Row;

use super::state::STATE;

/// " reload_hold=armed:patched:held:first_tick:passes".
pub fn status(row: &mut Row<'_>) {
    row.append_text(" reload_hold=");
    row.append_int(STATE.armed.get());
    row.append_char(b':');
    row.append_int(STATE.patched.get());
    row.append_char(b':');
    row.append_int(STATE.held.get());
    row.append_char(b':');
    row.append_u64(STATE.first_tick.get());
    row.append_char(b':');
    row.append_u64(STATE.passes.get());
}
