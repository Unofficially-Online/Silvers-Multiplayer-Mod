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

/// The probe asks before and after the stop, preserving the dropped reload's original tick.
pub fn leave(row: &mut Row<'_>) {
    row.append_text("leave=1 held=");
    row.append_int(STATE.held.get());
    row.append_text(" dropped=");
    let dropped = STATE.dropped.get() != 0;
    row.append_int(STATE.dropped.get());
    row.append_text(" held_since=");
    row.append_u64(if dropped { STATE.dropped_since.get() } else { STATE.first_tick.get() });
    row.append_text(" passes=");
    row.append_u64(STATE.passes.get());
}
