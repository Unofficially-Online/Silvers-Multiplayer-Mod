//! The main thread's check at every gate tick (C's render_rng_check): a failure stops the gate with reason 90.
use x4::{CText, Ordering};

use super::c_api;
use super::entry_install::entry;
use super::pins_verify::foreign_patch;
use super::state::STATE;

/// True while no failure was counted and the entry still holds ours with no foreign patch; else the stage names it
/// and a failure is counted (a counted failure stays).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if entry().load_plain::<usize>() != c_api::move_wrapped_code().value() {
        Some(c"entry_changed")
    } else if foreign_patch() {
        Some(c"foreign_patch")
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(CText::of(why));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
