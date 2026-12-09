//! The UI_HOLDS row: "holds=installed/on/adds/drops/passed_adds/passed_drops/native".
use x4::{Ordering, Row};

use super::state::{STATE, count};

/// The row; its length, 0 when it does not fit (uih_status; status_end's answer).
pub fn write_status(row: &mut Row<'_>) -> i32 {
    row.key("holds");
    row.append_int(STATE.installed.get()).append_text("/");
    row.append_int(STATE.on.load(Ordering::Relaxed)).append_text("/");
    row.append_i64(count(&STATE.adds)).append_text("/");
    row.append_i64(count(&STATE.drops)).append_text("/");
    row.append_i64(count(&STATE.passed_adds)).append_text("/");
    row.append_i64(count(&STATE.passed_drops)).append_text("/");
    row.append_uint(STATE.native_count.get());
    row.end()
}
