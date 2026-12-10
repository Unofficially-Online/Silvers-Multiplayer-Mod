//! The capture: this client's aim of each capture tick for its slot's record (where its player aims, in the frame
//! of its ship, with X4's manual aim and aim assist decisions); pilot_stock's capture asks it (paim_take).
use super::assist_resolve::assist_wanted;
use super::c_api;
use super::state::{STATE, count};
use super::track_compute::track;
use super::types::{STEER_ASSIST, STEER_MANUAL};

/// The capturing client's aim of this frame for its slot's record into `aim` and `steer`: 1 sampled, 0 not
/// readable, -1 no focus (paim_take).
pub fn take(slot: u32, aim: &mut [f32; 3], steer: &mut u8) -> i32 {
    if c_api::aim_armed() == 0 {
        return if slot == 1 { c_api::stock_aim_take(aim, steer) } else { 0 };
    }
    let script = STATE.script_on.get();
    if script != 0 {
        *aim = STATE.script_point.get();
        *steer = if script == 2 { STEER_ASSIST } else { 1 | STEER_MANUAL };
        if script == 1 && assist_wanted(true) {
            *steer |= STEER_ASSIST; // as a player with mouse steering
        }
        count(&STATE.counts.samples);
        if *steer & STEER_MANUAL != 0 {
            count(&STATE.counts.manual_samples);
        }
        if *steer & STEER_ASSIST != 0 {
            count(&STATE.counts.assist_samples);
        }
        c_api::note_sample(slot, aim, *steer);
        return 1;
    }
    if !c_api::stock_focused() {
        c_api::count_unfocused();
        return -1;
    }
    // The probe's frame: the slot's presentation scope for the sample.
    let mut resumed = false;
    if slot >= 2 && !c_api::presentation_open() {
        if c_api::presentation_slot() != slot {
            count(&STATE.counts.no_scope);
            return 0;
        }
        resumed = c_api::presentation_resume();
        if !resumed {
            count(&STATE.counts.no_scope);
            return 0;
        }
    }
    let ok = c_api::stock_aim_sample(aim, steer);
    if resumed {
        c_api::presentation_pause();
    }
    if !ok {
        count(&STATE.counts.sample_failures);
        return 0;
    }
    if c_api::manual_aim_now() != 0 {
        *steer |= STEER_MANUAL;
        count(&STATE.counts.manual_samples);
    }
    if assist_wanted(*steer & 1 != 0) {
        *steer |= STEER_ASSIST;
        count(&STATE.counts.assist_samples);
    }
    // As sampled: the presentation shows it now, the record carries it pilot_delay ticks later.
    c_api::note_sample(slot, aim, *steer);
    if *steer & STEER_MANUAL != 0 {
        track(slot, aim);
    }
    count(&STATE.counts.samples);
    1
}
