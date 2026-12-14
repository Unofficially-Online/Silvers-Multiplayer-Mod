//! The pick row window (native_gate_order_canon_rows), set before arming (C's oc_window).
use x4::CText;

use super::state::STATE;
use super::types::WINDOW_TICKS;

/// Rows for the ticks `from`..`to` (`to` 0: none); a rerun with the same window once armed is accepted. False for
/// a window that is not 1 <= from <= to with at most WINDOW_TICKS between them (the stage says "window").
pub fn set_window(from: u64, to: u64) -> bool {
    if STATE.installed.is_set() {
        return from == STATE.window_from.get() && to == STATE.window_to.get();
    }
    if to != 0 && (from < 1 || to < from || to - from > WINDOW_TICKS) {
        STATE.stage.set(CText::of(c"window"));
        return false;
    }
    STATE.window_from.set(from);
    STATE.window_to.set(to);
    true
}
