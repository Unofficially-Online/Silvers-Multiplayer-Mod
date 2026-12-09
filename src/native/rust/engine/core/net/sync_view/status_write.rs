//! The sync view's status row: "age_ms=<since the last> count=<taken> refused=<refused> view=<fields>".
use x4::Row;

use super::state::STATE;

/// Writes the row into `out` (C's sync_view_status after its checks: a verdict was taken, `out` is not empty): its
/// length, or 0 when it does not fit.
pub fn write_status(out: &mut [u8]) -> i32 {
    let now_ms = x4::net::tick_count_ms();
    let text = STATE.text.get().map(|c| c as u8);
    let mut row = Row::begin(out);
    row.append_text("age_ms=").append_u64(now_ms.wrapping_sub(STATE.at_ms.get()));
    row.append_text(" count=").append_u64(STATE.count.get());
    row.append_text(" refused=").append_u64(STATE.refused.get());
    row.append_text(" view=").append_chars(&text);
    row.end()
}
