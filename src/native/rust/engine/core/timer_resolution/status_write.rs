//! The timer resolution status row (C's timer_resolution_status).
use x4::Row;

use super::state::STATE;

/// "active=%d ms=%u".
pub fn status(row: &mut Row<'_>) {
    row.int("active", STATE.period_active.get());
    row.uint("ms", STATE.period_ms.get());
}
