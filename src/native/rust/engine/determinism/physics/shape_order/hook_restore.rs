//! X4's calls back: each patched call's displacement swapped from its stub to X4's callee by view_points'
//! compare-and-swap; a call found X4's already counts as restored (C: sorder_cas, sorder_unpatch, sorder_restore).
use x4::image::address;

use super::c_api::swap_rel;
use super::site_verify::{call_state, rel_to, stub};
use super::state::STATE;
use super::types::CALLS;

/// Call `i`'s displacement from `expected` to `value` in one compare-and-swap (C's sorder_cas).
pub fn swap_call(i: usize, expected: i32, value: i32) -> bool {
    swap_rel(STATE.calls.at(i).rva + 1, expected.to_le_bytes(), value.to_le_bytes())
}

/// Every call we patched back to X4's; true when none is left ours (C's sorder_unpatch).
pub fn unpatch() -> bool {
    for i in 0..CALLS {
        if STATE.done.get() & (1 << i) == 0 {
            continue;
        }
        let state = call_state(i);
        let back =
            state == 1 && swap_call(i, rel_to(i, stub(i)), rel_to(i, address(STATE.calls.at(i).target)));
        if back || state == 0 {
            STATE.done.set(STATE.done.get() & !(1 << i));
        }
    }
    STATE.done.get() == 0
}

/// At the stop: X4's calls back; installed cleared and restored set when every call is X4's again (C's
/// sorder_restore).
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if unpatch() {
        STATE.installed.set(false);
        STATE.restored.set(true);
    }
}
