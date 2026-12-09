//! The tick check: an exception out of X4's start, a slot not ours any more or a changed body stops the gate
//! (core/gate.c, SS_STOP_REASON).
use x4::{CText, Ordering, image};

use super::c_api;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::{SLOT_OFFSET, VTABLES};

/// Not installed, or every slot we swapped still holds the wrapper (plain loads, as C's) (C: ss_owned).
pub fn owned() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    let wrapper = c_api::wrapper_address();
    for (class, vtable) in VTABLES.iter().enumerate() {
        if STATE.swapped.get()[class] != 0
            && image::address(*vtable).offset(SLOT_OFFSET).load_plain::<usize>() != wrapper
        {
            return false;
        }
    }
    true
}

/// 1 while nothing failed; the stage names the failure (C: ss_check).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        STATE.stage.set(CText::of(c"exception"));
        return false;
    }
    let why = if !owned() {
        Some(CText::of(c"slot_changed"))
    } else if !pins() {
        Some(CText::of(c"block_changed"))
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(why);
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
