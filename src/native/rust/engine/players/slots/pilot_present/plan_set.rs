//! The UI's game plan, cockpit or first person, set through X4's own two handlers: as this client's own slot is
//! (pres_plan_set; pres_plan_follow stays C: game_plan_slot.h) and, on client 1, as X4's own player is (pres_plan_canon).
use core::sync::atomic::Ordering::SeqCst;

use x4::guard::{self, Filter};
use x4::{Address, data, image};

use super::state::STATE;
use super::{c_api, plan_find, rng_latch, rng_restore};

/// Both of X4's handlers are known and the plan is usable (pres_plan_state 1).
pub fn usable() -> bool {
    let handlers = STATE.plan.handlers.get();
    STATE.plan.state.get() == 1 && handlers[0].is_some() && handlers[1].is_some()
}

/// X4's handler `index` (0 sits, 1 on foot) run on the presenter under an access-violation guard; true after a
/// fault.
fn run_handler(index: usize, presenter: Address) -> bool {
    let (word, rng) = rng_latch::latch();
    let fault = guard::catch(Filter::AccessViolation, || {
        c_api::call_object(STATE.plan.handlers.at(index).expect("pres_plan_fn"), presenter);
    })
    .is_err();
    rng_restore::restore(rng, word);
    fault
}

/// A fault in a handler: counted, and the plan left to X4 from now on.
fn give_up() {
    STATE.counts.plan_faults.fetch_add(1, SeqCst);
    STATE.plan.state.set(-1);
}

/// The plan becomes first person or the cockpit through X4's own handler; scoped: as this client's slot, in a
/// scope (none now: the next tick asks again).
pub fn set(first_person: bool, scoped: bool) {
    if !usable() {
        return;
    }
    let Some((presenter, flag)) = plan_find::presenter() else {
        STATE.counts.plan_unreadable.fetch_add(1, SeqCst);
        return;
    };
    if (flag != 0) == first_person {
        return;
    }
    if scoped && !c_api::scope_enter() {
        return;
    }
    if STATE.plan.first.get() < 0 {
        STATE.plan.first.set(i32::from(flag != 0));
    }
    let fault = run_handler(usize::from(first_person), presenter);
    if scoped {
        c_api::scope_leave();
    }
    if fault {
        give_up();
        return;
    }
    STATE.counts.plan_changes.fetch_add(1, SeqCst);
}

/// Client 1: the plan X4's own player is in (walking with no control position, or seated), set through X4's own
/// handler on every live pass; in between the plan is X4's (pres_plan_canon).
pub fn canon() {
    if c_api::gate_slot() != 1
        || !usable()
        || c_api::foot_armed() == 0
        || c_api::stock_scope_slot() != 0
        || c_api::p1().is_null()
        || c_api::native_base().is_null()
    {
        return;
    }
    let Some(position) = c_api::p1().offset(data::player::CONTROL_POSITION).read::<i32>() else { return };
    let none_at = image::address_in(c_api::native_base(), data::player::global::CONTROL_POSITION_NONE.rva);
    let Some(none) = none_at.read::<i32>() else { return };
    let walks = c_api::foot_walking() != 0 && position == none;
    let sits = c_api::foot_sitting() != 0 && position != none;
    if !walks && !sits {
        return;
    }
    let Some((presenter, flag)) = plan_find::presenter() else {
        STATE.counts.plan_unreadable.fetch_add(1, SeqCst);
        return;
    };
    if (flag != 0) == walks {
        return;
    }
    if run_handler(usize::from(walks), presenter) {
        give_up();
        return;
    }
    STATE.counts.plan_changes.fetch_add(1, SeqCst);
}
