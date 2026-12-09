//! The row window (ul_window): every call of these ticks is a row. Before arming; a configuration rerun with the
//! same window is accepted once armed.
use super::state::STATE;
use super::types::WINDOW_MAX_TICKS;

/// Takes `from..to` (0/0: UI queries only); false for a window C refuses.
pub fn set_window(from: u64, to: u64) -> bool {
    if STATE.installed.get() != 0 {
        return from == STATE.window_from.get() && to == STATE.window_to.get();
    }
    if to != 0 && (from < 1 || to < from || to - from > WINDOW_MAX_TICKS) {
        return false;
    }
    STATE.window_from.set(from);
    STATE.window_to.set(to);
    true
}
