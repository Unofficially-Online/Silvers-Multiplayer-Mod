//! The NAV_SEARCH status row (C's navs_status).
use x4::{CText, Ordering, Row};

use super::state::{STATE, mode};
use super::types::Mode;

/// The mode's name as the row shows it.
fn mode_name() -> CText {
    match mode() {
        Mode::STEPS => CText::of(c"steps"),
        Mode::OBSERVE => CText::of(c"observe"),
        _ => CText::of(c"off"),
    }
}

/// Write the row's fields in C's order.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.int("restored", STATE.restored.get());
    row.ctext("mode", mode_name());
    row.ctext("stage", STATE.stage.get());
    row.u64("rate", STATE.rate.get());
    row.i64("searches", STATE.searches.load(Ordering::SeqCst));
    row.i64("steps", STATE.steps.load(Ordering::SeqCst));
    row.i64("stops", STATE.stops.load(Ordering::SeqCst));
    row.i64("timeouts", STATE.timeouts.load(Ordering::SeqCst));
    row.i64("max_steps", STATE.max_steps.load(Ordering::SeqCst));
    row.i64("max_free", STATE.max_free.load(Ordering::SeqCst));
    row.i64("calls", STATE.calls_seen.load(Ordering::SeqCst));
    row.key("window");
    row.append_u64(STATE.from.get());
    row.append_text(":");
    row.append_u64(STATE.to.get());
    row.int("wrapped", STATE.wrapped.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.i64("dropped", STATE.dropped.load(Ordering::SeqCst));
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
