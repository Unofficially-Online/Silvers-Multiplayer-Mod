//! The four event vtables' dispatch slots: X4's dispatch out, our wrapper in, and back at the stop. `at` is the
//! image in the game, a copy in the tests; the slot's address, its pins and its swap stay C (c_kept_slots.h).
use x4::Address;
use x4::hook::Code;

use super::c_api;
use super::state::STATE;
use super::types::{DispatchFn, EVENTS};

/// The address a dispatch function is called at, 0 none (C's `(void *)cvo_original[i]`).
fn function_address(function: Option<DispatchFn>) -> Address {
    function.map_or(Address::new(0), |function| Code::of(function).address())
}

/// 1 while the four dispatch slots hold our wrappers (cvo_intact_at).
pub fn intact_at(at: Address) -> bool {
    (0..EVENTS).all(|i| c_api::slot_word(at, i) == c_api::wrapper(i))
}

/// Our wrappers back to X4's dispatch, last event first; the owner and the ended owner forgotten
/// (cvo_restore_at; nothing when not installed).
pub fn restore_at(at: Address) {
    if STATE.installed.get() == 0 {
        return;
    }
    for i in (0..EVENTS).rev() {
        c_api::slot_swap(at, i, c_api::wrapper(i), function_address(STATE.original.get()[i]));
    }
    STATE.installed.set(0);
    STATE.owner.set(0);
    STATE.ended.set(0);
}

/// X4's dispatch out, our wrapper in, first event first; a failed swap undoes the ones before it
/// (cvo_install_at).
pub fn install_at(at: Address) -> bool {
    for i in 0..EVENTS {
        let mut original = STATE.original.get();
        original[i] = c_api::slot_word(at, i).as_c_fn::<DispatchFn>();
        STATE.original.set(original);
        if !c_api::slot_swap(at, i, function_address(original[i]), c_api::wrapper(i)) {
            for j in (0..i).rev() {
                c_api::slot_swap(at, j, c_api::wrapper(j), function_address(STATE.original.get()[j]));
            }
            return false;
        }
    }
    STATE.installed.set(1);
    true
}
