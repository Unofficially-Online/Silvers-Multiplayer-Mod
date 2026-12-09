//! Whose input a worker call answers: the slot whose replay scope is open, player 1's UI or stock replay, or none.
use super::c_api;
use super::state::STATE;

/// The input's slot; 0: not a replayed input (it passes as it came) (C: ifb_owner; tests: their seam).
pub fn owner() -> u32 {
    if let Some(test) = STATE.owner_test.get() {
        return test();
    }
    if !x4::gate::active() || !x4::gate::on_frame_thread() {
        return 0;
    }
    let scope = c_api::scope_slot();
    if scope != 0 {
        return scope;
    }
    if c_api::presentation_open() {
        return 0;
    }
    if c_api::ui_replaying() || c_api::stock_replaying() {
        return 1;
    }
    0
}
