//! Checks of slot 10's swaps: whether an object's pose block is ours now (render_display's rdisp_owns), and the
//! main thread's per-tick check that present mode has not failed (a failure stops the gate, reason 184).
use core::ffi::c_uint;
use core::sync::atomic::Ordering;

use x4::Address;

use super::c_api::{self, PILOT_SLOTS};
use super::state::STATE;
use super::types::{MODE_PRESENT, MODE_SWAP};

/// Whether slot 10 swapped `object`'s pose block (C's opred_owns).
pub fn owns(object: Address) -> bool {
    let mut i = 0;
    while STATE.open.count.get() != 0 && i < PILOT_SLOTS {
        if !c_api::open_at(i as c_uint).is_null() && STATE.open.object.at(i) == object {
            return true;
        }
        i += 1;
    }
    false
}

/// False once present mode failed while armed (C's opred_check_live; the failures read by an interlocked
/// compare-exchange of 0 with 0, as C).
pub fn live() -> bool {
    let arming = &STATE.arming;
    if arming.armed.get() == 0 || (arming.mode.get() != MODE_PRESENT && arming.mode.get() != MODE_SWAP) {
        return true;
    }
    let failures = match arming.failures.compare_exchange(0, 0, Ordering::SeqCst, Ordering::SeqCst) {
        Ok(previous) | Err(previous) => previous,
    };
    failures == 0
}
