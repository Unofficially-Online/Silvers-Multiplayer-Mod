//! At the stop: the CONSTRAINT trace off and X4's call back where ours stands (C: iorder_restore).
use super::c_api;
use super::site_verify::{call_state, rel_to, rel_to_sort};
use super::state::STATE;

/// The trace off; X4's sort call back; installed ends when it is back.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    c_api::trace_stop();
    if call_state() == 1 && c_api::swap_rel(rel_to(STATE.stub.get()), rel_to_sort()) {
        STATE.installed.set(false);
        STATE.restored.set(true);
    }
}
