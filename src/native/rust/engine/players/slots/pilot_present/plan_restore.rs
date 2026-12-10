//! The end of presenting: the game plan byte as it was before this module's first change, as X4's own player
//! (pres_plan_home).
use super::plan_set;
use super::state::STATE;

/// Sets the plan back unscoped when this module changed it, and forgets the first byte and the tellings.
pub fn plan_home() {
    let first = STATE.plan.first.get();
    if first >= 0 {
        plan_set::set(first != 0, false);
    }
    STATE.plan.first.set(-1);
    STATE.plan.kicked.set(0);
    STATE.plan.kick_due_tick.set(0);
}
