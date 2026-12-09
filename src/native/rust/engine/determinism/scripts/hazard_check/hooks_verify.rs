//! The gate tick's check: the wrappers still in the player timer and the block unchanged (C: hzc_check).
use x4::{CText, Ordering};

use super::c_api;
use super::pins_verify::pins;
use super::state::STATE;

/// False when a failure was seen (then the gate stops with reason 253); a lost wrapper or a changed block is
/// one, and its stage is kept.
pub fn verify() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if c_api::pt_hazard_lost() != 0 {
        Some(CText::of(c"timer_lost"))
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
