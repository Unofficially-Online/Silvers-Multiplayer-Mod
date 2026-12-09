//! The UI controller's three game-plan handlers (sits, on foot, stands up) as X4 calls them: the call is this
//! client's own player's, or must be left to X4, else it is held and counted.
use x4::{Address, Ordering};

use super::c_api;
use super::raises_filter::scope_slot;
use super::state::STATE;

/// The call goes on to X4 (udscr_plan_pass): a client of slot 2..N whose plan the presentation does not keep,
/// or the slot whose scope is open (none: slot 1) is this client's.
pub fn plan_pass(scope_slot: u32, own_slot: u32, presenting: bool) -> bool {
    if own_slot >= 2 && !presenting {
        return true;
    }
    (if scope_slot != 0 { scope_slot } else { 1 }) == own_slot
}

/// Handler `which` called for `controller` (udscr_plan_call).
pub fn plan_call(which: usize, controller: Address) {
    let presenting = c_api::presenting() != 0;
    if !plan_pass(scope_slot(), c_api::own_slot(), presenting) {
        STATE.plan_held.fetch_add(1, Ordering::SeqCst);
        return;
    }
    STATE.plan_shown.fetch_add(1, Ordering::SeqCst);
    c_api::call_plan(STATE.plan_original.get()[which], controller);
}
