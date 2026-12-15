//! Arming before the first step.
use core::sync::atomic::Ordering;

use x4::{OwnTable, float, gate, math};

use super::state::{NO_LAST, ROW_TICKS_MAX, STATE};

/// rows: 0 none, else the number of ticks with every unit change. Repeating the same arming (the loading-UI
/// reload) is accepted, another value refused.
pub fn arm(rows: f64) -> bool {
    if !gate::active()
        || !gate::on_frame_thread()
        || !math::isfinite(rows)
        || rows < 0.0
        || rows > f64::from(ROW_TICKS_MAX)
        || float::floor(rows) != rows
    {
        return false;
    }
    if STATE.armed.is_set() {
        return STATE.row_ticks.get() == float::to_u32_c(rows);
    }
    if gate::tick() != 0 {
        return false;
    }
    if rows != 0.0 && STATE.table.get().is_none() {
        STATE.table.set(OwnTable::allocate());
    }
    if rows != 0.0 && STATE.ring.get().is_none() {
        STATE.ring.set(OwnTable::allocate());
    }
    if rows != 0.0 && (STATE.table.get().is_none() || STATE.ring.get().is_none()) {
        return false;
    }
    if rows != 0.0 {
        crate::diagnostics::mem_count::buffer(&STATE.table);
        crate::diagnostics::mem_count::buffer(&STATE.ring);
    }
    if let Some(table) = STATE.table.get() {
        table.with_mut(|slots| slots.fill(NO_LAST));
    }
    STATE.table_count.set(0);
    STATE.table_full.set(0);
    STATE.row_drop.set(0);
    STATE.rows.store(0, Ordering::SeqCst);
    STATE.row_ticks.set(float::to_u32_c(rows));
    STATE.armed.set(true);
    true
}
