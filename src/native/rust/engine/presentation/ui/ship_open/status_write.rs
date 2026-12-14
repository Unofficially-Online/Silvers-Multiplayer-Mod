//! The open= part of PLAYER_SOUND: " open=on/installed/calls/slot_answers".
use x4::{Ordering, Row};

use super::state::STATE;

/// The part appended to the row; its length, 0 when it does not fit (sopen_status; status_end's answer).
pub fn write_status(row: &mut Row<'_>) -> i32 {
    row.key("open");
    row.append_int(STATE.on.get()).append_text("/");
    row.append_int(STATE.installed.get()).append_text("/");
    row.append_i64(STATE.calls.load(Ordering::Relaxed)).append_text("/");
    row.append_i64(STATE.slot_answers.load(Ordering::Relaxed));
    row.end()
}
