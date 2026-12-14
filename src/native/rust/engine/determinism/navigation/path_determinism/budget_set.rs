//! The pathing pass's clock budget lifted on the one manager we track (C: path_det_budget_frame).
use x4::Address;
use x4::data::pathing_manager;

use super::state::{STATE, stage};
use super::types::{BUDGET_LIFTED, BUDGET_NATIVE};

/// The budget word must be 8-aligned for the compare-and-swap.
const WORD_ALIGNMENT_MASK: usize = 7;

/// On MoveWorker before the pass is released: lift the budget once, then verify it stays lifted on the same
/// manager. A replaced or foreign-owned budget word fails closed instead of being adopted.
pub fn budget_frame(manager: Address) -> bool {
    if manager.is_null() || manager.offset(pathing_manager::PASS_BUDGET).value() & WORD_ALIGNMENT_MASK != 0 {
        stage(c"budget_manager");
        return false;
    }
    let word = manager.offset(pathing_manager::PASS_BUDGET);
    if !STATE.budget.manager.get().is_null() {
        let ok = manager == STATE.budget.manager.get() && word.load_seqcst_u64() == BUDGET_LIFTED;
        if !ok {
            stage(c"budget_owner");
        } else {
            STATE.budget.frames.bump();
        }
        return ok;
    }
    if word.compare_exchange_u64(BUDGET_NATIVE, BUDGET_LIFTED) != BUDGET_NATIVE {
        stage(c"budget_native");
        return false;
    }
    STATE.budget.manager.set(manager);
    STATE.budget.applied.set(true);
    STATE.budget.frames.bump();
    true
}
