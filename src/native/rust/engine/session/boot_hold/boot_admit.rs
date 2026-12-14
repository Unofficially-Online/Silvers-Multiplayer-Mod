//! The admission of the first gated step (main thread, boot phase 3 entry, after the radar's boot drain; the
//! MoveWorker is parked).
use x4::c::Opaque;
use x4::data::ai_director;
use x4::{CText, image};

use super::state::STATE;
use super::wakes_count::wakes;

/// True when the session may go on: the hold is not armed, or it held a call; false stops the gate
/// (boot_hold_admit).
pub fn admit() -> bool {
    if STATE.armed.get() == 0 {
        return true;
    }
    let director = image::load_global(&ai_director::global::INSTANCE);
    STATE.admit_pending.set(wakes(Opaque::of_value(director.value())));
    if STATE.held.get() == 0 {
        STATE.stage.set(CText::of(c"admit_unheld"));
        return false;
    }
    STATE.admitted.set(1);
    STATE.stage.set(CText::of(c"admitted"));
    true
}
