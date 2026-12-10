//! After slot 10's original (also on unwind): every swapped pose block word back to X4's block unless the engine
//! replaced it meanwhile (C's opred_present_leave).
use core::ffi::c_uint;
use core::sync::atomic::Ordering;

use x4::guard::{self, Filter};
use x4::{Address, CText};

use super::c_api::{self, PILOT_SLOTS};
use super::state::STATE;

/// The word at `at` from our `mine` back to X4's `saved`: 1 back, 0 the engine's own pointer stands, -1 faulted.
fn swap_back(at: Address, saved: Address, mine: Address) -> i32 {
    let expected = mine.value() as u64;
    match guard::catch(Filter::AccessViolation, || at.compare_exchange_u64(expected, saved.value() as u64)) {
        Ok(previous) => i32::from(previous == expected),
        Err(_) => -1,
    }
}

/// Puts back the swaps `entered` opened, the last slot first.
pub fn leave(entered: bool) {
    if !entered {
        return;
    }
    let present = &STATE.present;
    for i in (0..PILOT_SLOTS).rev() {
        let at = c_api::open_at(i as c_uint);
        if at.is_null() {
            continue;
        }
        match swap_back(at, STATE.open.saved.at(i), c_api::block_at(i as c_uint)) {
            1 => present.restored.bump(),
            // The engine's own pointer stands.
            0 => present.lost.bump(),
            _ => {
                STATE.arming.failures.fetch_add(1, Ordering::SeqCst);
                STATE.arming.stage.set(CText::of(c"present_restore"));
            }
        }
        c_api::open_at_set(i as c_uint, Address::NULL);
    }
    STATE.open.count.set(0);
}
