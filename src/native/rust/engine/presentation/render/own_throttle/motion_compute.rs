//! own_predict's command path for the own slot: the predicted smoothed throttle at T+1..T+h, given only when the
//! model has learnt enough and beats own_predict's own command model.
use super::c_api;
use super::setpoint_compute::predict;
use super::state::STATE;
use super::types::{ABSTAINS, Bank, MOTION_READY_SAMPLES, PATH_MAX};

/// The path into `path` (h entries); h when given, 0 and the cause counted when not (othr_motion_path).
pub fn motion_path(slot: u32, tick: u64, h: u32, path: &mut [f64]) -> u32 {
    if !STATE.arming.armed.is_set()
        || !STATE.arming.motion.is_set()
        || slot != STATE.arming.slot.get()
        || h == 0
        || h > PATH_MAX
    {
        STATE.counts.motion_why.bump_at(0);
        return 0;
    }
    if STATE.model.motion_samples.get() < MOTION_READY_SAMPLES {
        STATE.counts.motion_why.bump_at(1);
        return 0;
    }
    let motion_err = STATE.model.motion_err.get();
    if c_api::opred_command_ready(slot) != 0
        && motion_err > c_api::opred_command_error(slot)
        && motion_err > 1e-9
    {
        STATE.counts.motion_refused.bump();
        return 0;
    }
    let mut b = Bank::ZEROED;
    let mut s = 0.0f64;
    let mut partial = 0u32;
    if predict(slot, tick, h, &mut b, &mut s, Some(&mut *path), &mut partial) != ABSTAINS {
        STATE.counts.motion_why.bump_at(2);
        return 0;
    }
    if partial != 0 {
        STATE.counts.motion_why.bump_at(3);
        return 0;
    }
    if path[..h as usize].iter().any(|v| !v.is_finite()) {
        STATE.counts.motion_why.bump_at(4);
        return 0;
    }
    STATE.counts.motion_paths.bump();
    h
}
