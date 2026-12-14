//! The pathing pass's clock budget put back at the stop (C: path_det_restore).
use x4::Address;
use x4::data::pathing_manager;

use super::state::STATE;
use super::types::{BUDGET_LIFTED, BUDGET_NATIVE};

/// At the stop: put X4's budget back, only on a still-published manager that is the one we lifted.
pub fn restore() {
    if !STATE.budget.applied.is_set() {
        return;
    }
    let Some(published) = x4::image::read_global::<Address>(&pathing_manager::global::INSTANCE) else {
        return;
    };
    if published != STATE.budget.manager.get() {
        return;
    }
    if published.offset(pathing_manager::PASS_BUDGET).compare_exchange_u64(BUDGET_LIFTED, BUDGET_NATIVE)
        == BUDGET_LIFTED
    {
        STATE.budget.applied.set(false);
        STATE.budget.restored.set(true);
    }
}
