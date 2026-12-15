//! The five feel rules (gate.own_predict_feel): taken before the arming, afterwards only the same values.
use core::ffi::c_int;

use super::state::STATE;

/// Whether a rule's value is 0 or 1.
fn is_rule(value: c_int) -> bool {
    value == 0 || value == 1
}

/// The stop, turns, zones and smoothing rules, each 0 or 1: set before the arming; once armed, true only for the
/// values in force (opred_feel).
pub fn feel(stop: c_int, turns: c_int, zones: c_int, smooth: c_int, ramp: c_int) -> bool {
    if !is_rule(stop) || !is_rule(turns) || !is_rule(zones) || !is_rule(smooth) || !is_rule(ramp) {
        return false;
    }
    if STATE.arming.armed.get() != 0 {
        return STATE.stop_rule.get() == stop
            && STATE.turns_rule.get() == turns
            && STATE.zones_rule.get() == zones
            && STATE.smooth_rule.get() == smooth
            && STATE.ramp_rule.get() == ramp;
    }
    STATE.stop_rule.set(stop);
    STATE.turns_rule.set(turns);
    STATE.zones_rule.set(zones);
    STATE.smooth_rule.set(smooth);
    STATE.ramp_rule.set(ramp);
    true
}
