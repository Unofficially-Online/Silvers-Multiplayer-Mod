//! The slots given back: every slot we hold by compare-and-swap (a foreign value stays); the stop.
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::{SLOT_OFFSET, VTABLES};

/// Every slot we hold back to X4's start; true when none is left (C: ss_unswap).
pub fn unswap() -> bool {
    let mut all = true;
    for (class, vtable) in VTABLES.iter().enumerate() {
        if STATE.swapped.get()[class] == 0 {
            continue;
        }
        if c_api::swap_back(vtable + SLOT_OFFSET as u32) {
            let mut swapped = STATE.swapped.get();
            swapped[class] = 0;
            STATE.swapped.set(swapped);
        } else {
            all = false;
        }
    }
    all
}

/// At the stop: the wrapper off, then the slots back; installed stays while a foreign value holds one
/// (C: ss_restore).
pub fn restore() {
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() == 0 {
        return;
    }
    if !unswap() {
        return; // a foreign value stays
    }
    STATE.installed.set(0);
    STATE.restored.set(1);
}
