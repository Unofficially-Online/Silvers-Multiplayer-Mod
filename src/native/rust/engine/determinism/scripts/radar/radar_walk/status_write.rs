//! The RADAR_WALK status row (C's rwalk_status).
use x4::{CText, Ordering, Row};

use super::state::STATE;
use super::types::Mode;

/// The mode's name as the row shows it; C reads the mode once per comparison.
fn mode_name() -> CText {
    if STATE.mode.load(Ordering::SeqCst) == Mode::ON.value() {
        CText::of(c"on")
    } else if STATE.mode.load(Ordering::SeqCst) == Mode::CHECK.value() {
        CText::of(c"check")
    } else if STATE.mode.load(Ordering::SeqCst) == Mode::LEAN.value() {
        CText::of(c"lean")
    } else if STATE.mode.load(Ordering::SeqCst) == Mode::LEAN_CHECK.value() {
        CText::of(c"lean_check")
    } else {
        CText::of(c"off")
    }
}

/// Write the row's fields in C's order.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.ctext("mode", mode_name());
    row.int("intact", STATE.intact.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("walks", STATE.walks.load(Ordering::SeqCst));
    row.i64("children", STATE.children.load(Ordering::SeqCst));
    row.i64("taken", STATE.taken.load(Ordering::SeqCst));
    row.i64("checked", STATE.checked.load(Ordering::SeqCst));
    row.i64("bad", STATE.bad.load(Ordering::SeqCst));
    row.u64("failures", STATE.failures.get());
    row.int("restored", STATE.restored.get());
    row.i64("known", STATE.known.load(Ordering::SeqCst));
    row.i64("asked", STATE.asked.load(Ordering::SeqCst));
    row.int("lean_pins", STATE.lean_pinned.get());
}
