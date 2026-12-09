//! The gate boundary's check: the frames the md rule reads are still the script RNG's.
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;

/// Whether the rules may go on (C's glocal_frame); a lost frame source turns them off.
pub fn frames_verify() -> bool {
    if STATE.on.load(Ordering::SeqCst) == 0 {
        return true;
    }
    if c_api::script_rng_active() != 0 && c_api::script_rng_owned() != 0 && c_api::md_timed_owned() != 0 {
        return true;
    }
    STATE.stage.set(CText::of(c"guidance_frames"));
    STATE.on.swap(0, Ordering::SeqCst);
    false
}
