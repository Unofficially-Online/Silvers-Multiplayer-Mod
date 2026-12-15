//! The family's status row: armed or off, its claims, the drops, the scopes and the recorded and lost calls.
use x4::Row;

use super::state::{STATE, count};
use super::types::CALLS;

/// ui_inventory=armed|off claims= drops=<captured>/<refused> scopes= recorded= lost= (uiinv_status; the caller
/// answers status_length).
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    row.text("ui_inventory", if STATE.armed.is_set() { "armed" } else { "off" });
    row.uint("claims", if STATE.armed.is_set() { CALLS as u32 + 1 } else { 0 });
    row.key("drops").append_i64(count(&counts.drops_captured));
    row.append_text("/").append_i64(count(&counts.drops_refused));
    row.i64("drop_parts", count(&counts.drop_parts));
    row.i64("scopes", count(&counts.scopes));
    row.i64("recorded", count(&counts.recorded));
    row.i64("lost", count(&counts.lost));
}
